#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>

#include "dground/proto/command.hpp"

namespace dground::sim {

class TcpCmdServer {
 public:
  using CommandHandler = std::function<bool(std::uint16_t drone_id, proto::CommandCode code)>;

  TcpCmdServer(boost::asio::io_context& io,
               std::uint16_t port,
               CommandHandler on_command);

  void start();
  void stop();

  std::uint16_t local_port() const;

 private:
  class Session : public std::enable_shared_from_this<Session> {
   public:
    Session(boost::asio::ip::tcp::socket socket, CommandHandler on_command);
    void start();
    void close();

   private:
    void read_header();
    void read_payload();
    void enqueue_frame(std::array<std::byte, proto::kCommandFrameTotalSize> frame);
    void do_write();

    boost::asio::ip::tcp::socket socket_;
    CommandHandler on_command_;
    std::array<std::byte, proto::kCommandLengthHeaderSize> header_buf_{};
    std::array<std::byte, proto::kCommandPayloadSize> payload_buf_{};
    std::deque<std::array<std::byte, proto::kCommandFrameTotalSize>> tx_queue_;
    bool write_in_flight_ = false;
    bool closed_ = false;
  };

  void do_accept();

  boost::asio::ip::tcp::acceptor acceptor_;
  CommandHandler on_command_;
  std::weak_ptr<Session> active_session_;
  bool stopped_ = false;
};

}  // namespace dground::sim
