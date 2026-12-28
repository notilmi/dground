#include "udp_sender.hpp"

#include <algorithm>
#include <chrono>
#include <memory>

#include <boost/asio/buffer.hpp>
#include <boost/asio/ip/address.hpp>
#include <boost/asio/steady_timer.hpp>

namespace dground::sim {

UdpSender::UdpSender(boost::asio::io_context& io,
                     std::string_view host,
                     std::uint16_t port,
                     double drop_rate,
                     double reorder_rate,
                     std::uint32_t seed)
    : io_(io),
      socket_(io, boost::asio::ip::udp::v4()),
      drop_rate_(std::clamp(drop_rate, 0.0, 1.0)),
      reorder_rate_(std::clamp(reorder_rate, 0.0, 1.0)),
      rng_(seed) {
  boost::system::error_code ec;
  auto addr = boost::asio::ip::make_address(host, ec);
  if (ec) {
    boost::asio::ip::udp::resolver resolver(io);
    auto results = resolver.resolve(boost::asio::ip::udp::v4(), std::string(host),
                                    std::to_string(port));
    target_ = *results.begin();
  } else {
    target_ = boost::asio::ip::udp::endpoint(addr, port);
  }
}

void UdpSender::send_packet(const PacketBytes& packet) {
  if (drop_rate_ > 0.0 && unit_dist_(rng_) < drop_rate_) {
    ++dropped_count_;
    return;
  }

  if (reorder_rate_ > 0.0 && unit_dist_(rng_) < reorder_rate_) {
    ++reordered_count_;
    auto timer = std::make_shared<boost::asio::steady_timer>(
        io_, std::chrono::milliseconds(delay_ms_dist_(rng_)));
    timer->async_wait([this, timer, packet](const boost::system::error_code& ec) {
      if (!ec) {
        send_now(packet);
      }
    });
    return;
  }

  send_now(packet);
}

void UdpSender::send_now(const PacketBytes& packet) {
  auto buf = std::make_shared<PacketBytes>(packet);
  ++sent_count_;
  socket_.async_send_to(
      boost::asio::buffer(*buf), target_,
      [buf](const boost::system::error_code& /*ec*/, std::size_t /*bytes_sent*/) {});
}

}  // namespace dground::sim
