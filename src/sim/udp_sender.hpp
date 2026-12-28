#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/udp.hpp>

#include "dground/proto/telemetry.hpp"

namespace dground::sim {

class UdpSender {
 public:
  using PacketBytes = std::array<std::byte, proto::kTelemetrySize>;

  UdpSender(boost::asio::io_context& io, std::string_view host, std::uint16_t port);

  void send_packet(const PacketBytes& packet);

  std::uint64_t sent_count() const noexcept { return sent_count_; }

 private:
  boost::asio::ip::udp::socket socket_;
  boost::asio::ip::udp::endpoint target_;
  std::uint64_t sent_count_ = 0;
};

}  // namespace dground::sim
