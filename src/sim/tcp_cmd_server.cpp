#include "tcp_cmd_server.hpp"

#include <utility>

#include <boost/asio/buffer.hpp>
#include <boost/asio/read.hpp>
#include <boost/asio/write.hpp>

namespace dground::sim {

TcpCmdServer::Session::Session(boost::asio::ip::tcp::socket socket,
                               CommandHandler on_command)
    : socket_(std::move(socket)), on_command_(std::move(on_command)) {}

void TcpCmdServer::Session::start() {
  read_header();
}

void TcpCmdServer::Session::close() {
  if (closed_) return;
  closed_ = true;
  boost::system::error_code ec;
  socket_.close(ec);
}

void TcpCmdServer::Session::read_header() {
  if (closed_) return;
  boost::asio::async_read(
      socket_, boost::asio::buffer(header_buf_),
      [self = shared_from_this()](const boost::system::error_code& ec, std::size_t) {
        if (ec || self->closed_) {
          self->close();
          return;
        }
        auto len = proto::decode_command_length(self->header_buf_);
        if (!len.has_value()) {
          // Spec: receiver closes the TCP connection if length != 6.
          self->close();
          return;
        }
        self->read_payload();
      });
}

void TcpCmdServer::Session::read_payload() {
  if (closed_) return;
  boost::asio::async_read(
      socket_, boost::asio::buffer(payload_buf_),
      [self = shared_from_this()](const boost::system::error_code& ec, std::size_t) {
        if (ec || self->closed_) {
          self->close();
          return;
        }
        auto payload = proto::decode_command_payload(self->payload_buf_);
        if (!payload.has_value() || payload->kind != proto::CommandKind::Command) {
          self->close();
          return;
        }

        const auto code = static_cast<proto::CommandCode>(payload->code);
        const bool accepted =
            self->on_command_ ? self->on_command_(payload->drone_id, code) : false;

        proto::CommandPayload ack{
            .kind = proto::CommandKind::Ack,
            .command_id = payload->command_id,
            .drone_id = payload->drone_id,
            .code = static_cast<std::uint8_t>(
                accepted ? proto::AckCode::Accepted : proto::AckCode::Rejected),
        };
        std::array<std::byte, proto::kCommandFrameTotalSize> frame{};
        if (proto::encode_command_frame(ack, frame)) {
          self->enqueue_frame(frame);
        }
        self->read_header();
      });
}

void TcpCmdServer::Session::enqueue_frame(
    std::array<std::byte, proto::kCommandFrameTotalSize> frame) {
  tx_queue_.push_back(frame);
  if (!write_in_flight_) {
    do_write();
  }
}

void TcpCmdServer::Session::do_write() {
  if (closed_ || tx_queue_.empty()) return;
  write_in_flight_ = true;
  boost::asio::async_write(
      socket_, boost::asio::buffer(tx_queue_.front()),
      [self = shared_from_this()](const boost::system::error_code& ec, std::size_t) {
        self->write_in_flight_ = false;
        if (ec || self->closed_) {
          self->close();
          return;
        }
        self->tx_queue_.pop_front();
        self->do_write();
      });
}

TcpCmdServer::TcpCmdServer(boost::asio::io_context& io,
                           std::uint16_t port,
                           CommandHandler on_command)
    : acceptor_(io, boost::asio::ip::tcp::endpoint(boost::asio::ip::tcp::v4(), port)),
      on_command_(std::move(on_command)) {}

void TcpCmdServer::start() {
  stopped_ = false;
  do_accept();
}

void TcpCmdServer::stop() {
  stopped_ = true;
  boost::system::error_code ec;
  acceptor_.close(ec);
  if (auto s = active_session_.lock()) {
    s->close();
  }
}

std::uint16_t TcpCmdServer::local_port() const {
  return acceptor_.local_endpoint().port();
}

void TcpCmdServer::do_accept() {
  if (stopped_) return;
  acceptor_.async_accept(
      [this](const boost::system::error_code& ec, boost::asio::ip::tcp::socket socket) {
        if (stopped_ || ec == boost::asio::error::operation_aborted) {
          return;
        }
        if (!ec) {
          if (auto prev = active_session_.lock()) {
            prev->close();
          }
          auto session = std::make_shared<Session>(std::move(socket), on_command_);
          active_session_ = session;
          session->start();
        }
        do_accept();
      });
}

}  // namespace dground::sim
