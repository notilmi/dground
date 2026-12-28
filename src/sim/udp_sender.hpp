#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string_view>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/udp.hpp>

#include "dground/proto/telemetry.hpp"

namespace dground::sim {

class UdpSender {
 public:
  using PacketBytes = std::array<std::byte, proto::kTelemetrySize>;

  UdpSender(boost::asio::io_context& io,
            std::string_view host,
            std::uint16_t port,
            double drop_rate = 0.0,
            double reorder_rate = 0.0,
            std::uint32_t seed = std::random_device{}());

  void send_packet(const PacketBytes& packet);

  std::uint64_t sent_count() const noexcept { return sent_count_; }
  std::uint64_t dropped_count() const noexcept { return dropped_count_; }
  std::uint64_t reordered_count() const noexcept { return reordered_count_; }

 private:
  void send_now(const PacketBytes& packet);

  boost::asio::io_context& io_;
  boost::asio::ip::udp::socket socket_;
  boost::asio::ip::udp::endpoint target_;
  double drop_rate_;
  double reorder_rate_;
  std::mt19937 rng_;
  std::uniform_real_distribution<double> unit_dist_{0.0, 1.0};
  std::uniform_int_distribution<int> delay_ms_dist_{20, 80};
  std::uint64_t sent_count_ = 0;
  std::uint64_t dropped_count_ = 0;
  std::uint64_t reordered_count_ = 0;
};

}  // namespace dground::sim
