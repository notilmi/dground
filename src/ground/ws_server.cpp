#include "ws_server.hpp"

#include <utility>
#include <vector>

#include <boost/asio/bind_executor.hpp>
#include <boost/asio/buffer.hpp>
#include <boost/asio/post.hpp>
#include <boost/beast/core/error.hpp>
#include <boost/beast/websocket/rfc6455.hpp>

namespace dground::ground {

WsSession::WsSession(std::uint64_t id,
                     boost::asio::ip::tcp::socket socket,
                     TextCallback on_text,
                     CloseCallback on_close)
    : id_(id),
      ws_(std::move(socket)),
      strand_(ws_.get_executor()),
      on_text_(std::move(on_text)),
      on_close_(std::move(on_close)) {}

void WsSession::start() {
  boost::asio::post(strand_, [self = shared_from_this()] { self->do_accept(); });
}

void WsSession::do_accept() {
  ws_.set_option(boost::beast::websocket::stream_base::timeout::suggested(
      boost::beast::role_type::server));
  ws_.async_accept(boost::asio::bind_executor(
      strand_, [self = shared_from_this()](boost::beast::error_code ec) {
        if (ec) {
          self->close();
          return;
        }
        self->do_read();
      }));
}

void WsSession::do_read() {
  if (closed_) return;
  ws_.async_read(
      rx_buffer_,
      boost::asio::bind_executor(
          strand_, [self = shared_from_this()](boost::beast::error_code ec, std::size_t) {
            if (ec) {
              self->close();
              return;
            }
            if (self->ws_.got_text() && self->on_text_) {
              const auto data = self->rx_buffer_.data();
              std::string msg(static_cast<const char*>(data.data()), data.size());
              self->on_text_(self->id_, msg);
            }
            self->rx_buffer_.consume(self->rx_buffer_.size());
            self->do_read();
          }));
}

void WsSession::enqueue_telemetry(PacketBytes packet) {
  boost::asio::post(strand_, [self = shared_from_this(), packet]() {
    if (self->closed_) return;
    if (self->telemetry_queue_.size() >= kMaxTelemetryQueue) {
      self->telemetry_queue_.pop_front();  // NFR-04: drop oldest first
    }
    self->telemetry_queue_.push_back(packet);
    if (!self->write_in_flight_) {
      self->do_write();
    }
  });
}

void WsSession::enqueue_text(std::string text) {
  boost::asio::post(strand_, [self = shared_from_this(), text = std::move(text)]() mutable {
    if (self->closed_) return;
    self->text_queue_.push_back(std::move(text));
    if (!self->write_in_flight_) {
      self->do_write();
    }
  });
}

void WsSession::do_write() {
  if (closed_) return;

  if (!text_queue_.empty()) {
    current_tx_.is_binary = false;
    current_tx_.text = std::move(text_queue_.front());
    text_queue_.pop_front();
    ws_.text(true);
    write_in_flight_ = true;
    ws_.async_write(
        boost::asio::buffer(current_tx_.text),
        boost::asio::bind_executor(
            strand_, [self = shared_from_this()](boost::beast::error_code ec, std::size_t) {
              self->write_in_flight_ = false;
              if (ec) {
                self->close();
                return;
              }
              self->do_write();
            }));
    return;
  }

  if (!telemetry_queue_.empty()) {
    current_tx_.is_binary = true;
    current_tx_.binary = telemetry_queue_.front();
    telemetry_queue_.pop_front();
    ws_.binary(true);
    write_in_flight_ = true;
    ws_.async_write(
        boost::asio::buffer(current_tx_.binary),
        boost::asio::bind_executor(
            strand_, [self = shared_from_this()](boost::beast::error_code ec, std::size_t) {
              self->write_in_flight_ = false;
              if (ec) {
                self->close();
                return;
              }
              self->do_write();
            }));
  }
}

void WsSession::close() {
  if (closed_) return;
  closed_ = true;
  boost::beast::error_code ec;
  ws_.next_layer().socket().close(ec);
  if (on_close_) {
    on_close_(id_);
  }
}

WsServer::WsServer(boost::asio::io_context& io, std::uint16_t port, TextCallback on_text)
    : io_(io),
      acceptor_(io, boost::asio::ip::tcp::endpoint(boost::asio::ip::tcp::v4(), port)),
      on_text_(std::move(on_text)) {}

void WsServer::start() {
  stopped_ = false;
  do_accept();
}

void WsServer::stop() {
  stopped_ = true;
  boost::system::error_code ec;
  acceptor_.close(ec);

  std::vector<std::shared_ptr<WsSession>> to_close;
  {
    std::lock_guard lock(sessions_mutex_);
    for (auto& [_, session] : sessions_) {
      to_close.push_back(session);
    }
    sessions_.clear();
  }
  for (auto& s : to_close) {
    s->close();
  }
}

std::uint16_t WsServer::local_port() const {
  return acceptor_.local_endpoint().port();
}

std::size_t WsServer::session_count() const {
  std::lock_guard lock(sessions_mutex_);
  return sessions_.size();
}

void WsServer::broadcast_telemetry(PacketBytes packet) {
  std::vector<std::shared_ptr<WsSession>> snapshot;
  {
    std::lock_guard lock(sessions_mutex_);
    snapshot.reserve(sessions_.size());
    for (auto& [_, session] : sessions_) {
      snapshot.push_back(session);
    }
  }
  for (auto& s : snapshot) {
    s->enqueue_telemetry(packet);
  }
}

void WsServer::send_text(std::uint64_t session_id, std::string text) {
  std::shared_ptr<WsSession> target;
  {
    std::lock_guard lock(sessions_mutex_);
    if (auto it = sessions_.find(session_id); it != sessions_.end()) {
      target = it->second;
    }
  }
  if (target) {
    target->enqueue_text(std::move(text));
  }
}

void WsServer::do_accept() {
  if (stopped_) return;
  acceptor_.async_accept(
      boost::asio::make_strand(io_),
      [this](boost::system::error_code ec, boost::asio::ip::tcp::socket socket) {
        if (stopped_ || ec == boost::asio::error::operation_aborted) {
          return;
        }
        if (!ec) {
          std::uint64_t id = 0;
          std::shared_ptr<WsSession> session;
          {
            std::lock_guard lock(sessions_mutex_);
            id = next_id_++;
            session = std::make_shared<WsSession>(
                id, std::move(socket), on_text_,
                [this](std::uint64_t closed_id) { remove_session(closed_id); });
            sessions_.emplace(id, session);
          }
          session->start();
        }
        do_accept();
      });
}

void WsServer::remove_session(std::uint64_t id) {
  std::lock_guard lock(sessions_mutex_);
  sessions_.erase(id);
}

}  // namespace dground::ground
