#include "tcp_cmd_client.hpp"

#include <utility>

#include <boost/asio/bind_executor.hpp>
#include <boost/asio/buffer.hpp>
#include <boost/asio/connect.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/read.hpp>
#include <boost/asio/write.hpp>

namespace dground::ground {

TcpCmdClient::TcpCmdClient(boost::asio::io_context& io,
                           std::string host,
                           std::uint16_t port,
                           ReplyCallback on_reply,
                           std::chrono::milliseconds timeout)
    : io_(io),
      strand_(io.get_executor()),
      socket_(strand_),
      reconnect_timer_(strand_),
      host_(std::move(host)),
      port_(port),
      on_reply_(std::move(on_reply)),
      timeout_(timeout) {}

void TcpCmdClient::start() {
  boost::asio::post(strand_, [this] {
    stopped_ = false;
    do_connect();
  });
}

void TcpCmdClient::stop() {
  boost::asio::post(strand_, [this] {
    stopped_ = true;
    reconnect_timer_.cancel();
    handle_disconnect();
  });
}

void TcpCmdClient::send_command(std::uint64_t session_id,
                                std::uint64_t request_id,
                                std::uint16_t drone_id,
                                proto::CommandCode code) {
  boost::asio::post(strand_, [this, session_id, request_id, drone_id, code] {
    if (stopped_ || !connected_) {
      if (on_reply_) {
        on_reply_(session_id, request_id, CommandStatus::Rejected);
      }
      return;
    }

    const std::uint16_t cmd_id = next_command_id_++;
    if (next_command_id_ == 0) next_command_id_ = 1;

    proto::CommandPayload payload{
        .kind = proto::CommandKind::Command,
        .command_id = cmd_id,
        .drone_id = drone_id,
        .code = static_cast<std::uint8_t>(code),
    };
    std::array<std::byte, proto::kCommandFrameTotalSize> frame{};
    if (!proto::encode_command_frame(payload, frame)) {
      if (on_reply_) {
        on_reply_(session_id, request_id, CommandStatus::Rejected);
      }
      return;
    }

    auto timer = std::make_shared<boost::asio::steady_timer>(strand_, timeout_);
    timer->async_wait(boost::asio::bind_executor(
        strand_, [this, cmd_id](const boost::system::error_code& ec) {
          if (ec) return;
          if (auto it = pending_.find(cmd_id); it != pending_.end()) {
            const auto sid = it->second.session_id;
            const auto rid = it->second.request_id;
            pending_.erase(it);
            if (on_reply_) {
              on_reply_(sid, rid, CommandStatus::Timeout);
            }
          }
        }));

    pending_.emplace(cmd_id, PendingCommand{
                                 .session_id = session_id,
                                 .request_id = request_id,
                                 .timer = std::move(timer),
                             });
    tx_queue_.push_back(frame);
    if (!write_in_flight_) {
      do_write();
    }
  });
}

void TcpCmdClient::do_connect() {
  if (stopped_) return;
  boost::system::error_code ec;
  boost::asio::ip::tcp::resolver resolver(io_);
  auto results = resolver.resolve(host_, std::to_string(port_), ec);
  if (ec) {
    schedule_reconnect();
    return;
  }

  boost::asio::async_connect(
      socket_, results,
      boost::asio::bind_executor(
          strand_, [this](const boost::system::error_code& conn_ec,
                          const boost::asio::ip::tcp::endpoint&) {
            if (stopped_) return;
            if (conn_ec) {
              schedule_reconnect();
              return;
            }
            connected_ = true;
            read_header();
          }));
}

void TcpCmdClient::schedule_reconnect() {
  if (stopped_) return;
  reconnect_timer_.expires_after(std::chrono::milliseconds(500));
  reconnect_timer_.async_wait(boost::asio::bind_executor(
      strand_, [this](const boost::system::error_code& ec) {
        if (!ec && !stopped_) {
          do_connect();
        }
      }));
}

void TcpCmdClient::handle_disconnect() {
  connected_ = false;
  write_in_flight_ = false;
  tx_queue_.clear();
  boost::system::error_code ec;
  socket_.close(ec);

  // Spec: if TCP drops, pending commands fail and are not retried automatically.
  auto pending_copy = std::move(pending_);
  pending_.clear();
  for (auto& [_, item] : pending_copy) {
    if (item.timer) item.timer->cancel();
    if (on_reply_) {
      on_reply_(item.session_id, item.request_id, CommandStatus::Rejected);
    }
  }
}

void TcpCmdClient::read_header() {
  if (stopped_ || !connected_) return;
  boost::asio::async_read(
      socket_, boost::asio::buffer(header_buf_),
      boost::asio::bind_executor(
          strand_, [this](const boost::system::error_code& ec, std::size_t) {
            if (ec || stopped_) {
              handle_disconnect();
              schedule_reconnect();
              return;
            }
            auto len = proto::decode_command_length(header_buf_);
            if (!len.has_value()) {
              handle_disconnect();
              schedule_reconnect();
              return;
            }
            read_payload();
          }));
}

void TcpCmdClient::read_payload() {
  if (stopped_ || !connected_) return;
  boost::asio::async_read(
      socket_, boost::asio::buffer(payload_buf_),
      boost::asio::bind_executor(
          strand_, [this](const boost::system::error_code& ec, std::size_t) {
            if (ec || stopped_) {
              handle_disconnect();
              schedule_reconnect();
              return;
            }
            auto payload = proto::decode_command_payload(payload_buf_);
            if (!payload.has_value() || payload->kind != proto::CommandKind::Ack) {
              handle_disconnect();
              schedule_reconnect();
              return;
            }

            if (auto it = pending_.find(payload->command_id); it != pending_.end()) {
              const auto sid = it->second.session_id;
              const auto rid = it->second.request_id;
              if (it->second.timer) it->second.timer->cancel();
              pending_.erase(it);
              const auto status =
                  (payload->code == static_cast<std::uint8_t>(proto::AckCode::Accepted))
                      ? CommandStatus::Accepted
                      : CommandStatus::Rejected;
              if (on_reply_) {
                on_reply_(sid, rid, status);
              }
            }
            read_header();
          }));
}

void TcpCmdClient::do_write() {
  if (stopped_ || !connected_ || tx_queue_.empty()) return;
  write_in_flight_ = true;
  boost::asio::async_write(
      socket_, boost::asio::buffer(tx_queue_.front()),
      boost::asio::bind_executor(
          strand_, [this](const boost::system::error_code& ec, std::size_t) {
            write_in_flight_ = false;
            if (ec || stopped_) {
              handle_disconnect();
              schedule_reconnect();
              return;
            }
            tx_queue_.pop_front();
            do_write();
          }));
}

}  // namespace dground::ground
