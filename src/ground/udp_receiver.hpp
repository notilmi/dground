#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/udp.hpp>

#include "dground/proto/telemetry.hpp"

namespace dground::ground {

class UdpReceiver {
 public:
  using PacketCallback = std::function<void(const proto::TelemetryView&)>;
  using InvalidCallback = std::function<void(proto::TelemetryError)>;

  UdpReceiver(boost::asio::io_context& io,
              std::uint16_t port,
              PacketCallback on_packet,
              InvalidCallback on_invalid = {});

  void start();
  void stop();

  std::uint16_t local_port() const;
  std::uint64_t accepted_count() const noexcept {
    return accepted_.load(std::memory_order_relaxed);
  }
  std::uint64_t rejected_count() const noexcept {
    return rejected_.load(std::memory_order_relaxed);
  }

 private:
  void do_receive();

  boost::asio::ip::udp::socket socket_;
  boost::asio::ip::udp::endpoint remote_endpoint_;
  // Larger than kTelemetrySize so oversized datagrams are detected rather than truncated.
  std::array<std::byte, 64> rx_buffer_{};
  PacketCallback on_packet_;
  InvalidCallback on_invalid_;
  std::atomic<std::uint64_t> accepted_{0};
  std::atomic<std::uint64_t> rejected_{0};
  std::atomic<bool> stopped_{false};
};

}  // namespace dground::ground
