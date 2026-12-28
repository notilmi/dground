#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/strand.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/core/tcp_stream.hpp>
#include <boost/beast/websocket/stream.hpp>

#include "dground/proto/telemetry.hpp"

namespace dground::ground {

class WsServer;

class WsSession : public std::enable_shared_from_this<WsSession> {
 public:
  static constexpr std::size_t kMaxTelemetryQueue = 256;

  using PacketBytes = std::array<std::byte, proto::kTelemetrySize>;
  using TextCallback = std::function<void(std::uint64_t session_id, std::string_view)>;
  using CloseCallback = std::function<void(std::uint64_t session_id)>;

  WsSession(std::uint64_t id,
            boost::asio::ip::tcp::socket socket,
            TextCallback on_text,
            CloseCallback on_close);

  std::uint64_t id() const noexcept { return id_; }

  void start();
  void enqueue_telemetry(PacketBytes packet);
  void enqueue_text(std::string text);
  void close();

 private:
  struct OutboundFrame {
    bool is_binary = true;
    PacketBytes binary{};
    std::string text;
  };

  void do_accept();
  void do_read();
  void do_write();

  std::uint64_t id_;
  boost::beast::websocket::stream<boost::beast::tcp_stream> ws_;
  boost::asio::any_io_executor strand_;
  boost::beast::flat_buffer rx_buffer_;

  // Separate bounded telemetry queue (max 256, drop-oldest) and control text queue
  // so telemetry bursts never evict JSON command ACKs.
  std::deque<PacketBytes> telemetry_queue_;
  std::deque<std::string> text_queue_;
  OutboundFrame current_tx_{};
  bool write_in_flight_ = false;
  bool closed_ = false;

  TextCallback on_text_;
  CloseCallback on_close_;
};

class WsServer {
 public:
  using PacketBytes = WsSession::PacketBytes;
  using TextCallback = WsSession::TextCallback;

  WsServer(boost::asio::io_context& io,
           std::uint16_t port,
           TextCallback on_text = {});

  void start();
  void stop();

  std::uint16_t local_port() const;
  std::size_t session_count() const;

  void broadcast_telemetry(PacketBytes packet);
  void send_text(std::uint64_t session_id, std::string text);

 private:
  void do_accept();
  void remove_session(std::uint64_t id);

  boost::asio::io_context& io_;
  boost::asio::ip::tcp::acceptor acceptor_;
  TextCallback on_text_;
  mutable std::mutex sessions_mutex_;
  std::unordered_map<std::uint64_t, std::shared_ptr<WsSession>> sessions_;
  std::uint64_t next_id_ = 1;
  bool stopped_ = false;
};

}  // namespace dground::ground
