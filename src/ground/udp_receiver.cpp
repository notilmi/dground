#include "udp_receiver.hpp"

#include <span>
#include <utility>

#include <boost/asio/buffer.hpp>

namespace dground::ground {

UdpReceiver::UdpReceiver(boost::asio::io_context& io,
                         std::uint16_t port,
                         PacketCallback on_packet,
                         InvalidCallback on_invalid)
    : socket_(io, boost::asio::ip::udp::endpoint(boost::asio::ip::udp::v4(), port)),
      on_packet_(std::move(on_packet)),
      on_invalid_(std::move(on_invalid)) {}

void UdpReceiver::start() {
  stopped_.store(false, std::memory_order_release);
  do_receive();
}

void UdpReceiver::stop() {
  stopped_.store(true, std::memory_order_release);
  boost::system::error_code ec;
  socket_.close(ec);
}

std::uint16_t UdpReceiver::local_port() const {
  return socket_.local_endpoint().port();
}

void UdpReceiver::do_receive() {
  if (stopped_.load(std::memory_order_acquire)) return;

  socket_.async_receive_from(
      boost::asio::buffer(rx_buffer_), remote_endpoint_,
      [this](const boost::system::error_code& ec, std::size_t bytes_received) {
        if (stopped_.load(std::memory_order_acquire) ||
            ec == boost::asio::error::operation_aborted) {
          return;
        }
        if (!ec) {
          const std::span<const std::byte> datagram(rx_buffer_.data(), bytes_received);
          auto parsed = proto::TelemetryView::parse(datagram);
          if (parsed.has_value()) {
            accepted_.fetch_add(1, std::memory_order_relaxed);
            if (on_packet_) {
              on_packet_(*parsed);
            }
          } else {
            rejected_.fetch_add(1, std::memory_order_relaxed);
            if (on_invalid_) {
              on_invalid_(parsed.error());
            }
          }
        }
        do_receive();
      });
}

}  // namespace dground::ground
