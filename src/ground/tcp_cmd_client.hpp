#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/strand.hpp>

#include "dground/proto/command.hpp"

namespace dground::ground {

enum class CommandStatus : std::uint8_t {
  Accepted,
  Rejected,
  Timeout,
};

class TcpCmdClient {
 public:
  using ReplyCallback =
      std::function<void(std::uint64_t session_id, std::uint64_t request_id, CommandStatus status)>;

  TcpCmdClient(boost::asio::io_context& io,
               std::string host,
               std::uint16_t port,
               ReplyCallback on_reply,
               std::chrono::milliseconds timeout = std::chrono::seconds(2));

  void start();
  void stop();

  void send_command(std::uint64_t session_id,
                    std::uint64_t request_id,
                    std::uint16_t drone_id,
                    proto::CommandCode code);

 private:
  struct PendingCommand {
    std::uint64_t session_id = 0;
    std::uint64_t request_id = 0;
    std::shared_ptr<boost::asio::steady_timer> timer;
  };

  void do_connect();
  void schedule_reconnect();
  void handle_disconnect();
  void read_header();
  void read_payload();
  void do_write();

  boost::asio::io_context& io_;
  boost::asio::strand<boost::asio::io_context::executor_type> strand_;
  boost::asio::ip::tcp::socket socket_;
  boost::asio::steady_timer reconnect_timer_;
  std::string host_;
  std::uint16_t port_;
  ReplyCallback on_reply_;
  std::chrono::milliseconds timeout_;

  bool connected_ = false;
  bool stopped_ = false;
  bool write_in_flight_ = false;
  std::uint16_t next_command_id_ = 1;

  std::array<std::byte, proto::kCommandLengthHeaderSize> header_buf_{};
  std::array<std::byte, proto::kCommandPayloadSize> payload_buf_{};
  std::deque<std::array<std::byte, proto::kCommandFrameTotalSize>> tx_queue_;
  std::unordered_map<std::uint16_t, PendingCommand> pending_;
};

}  // namespace dground::ground
