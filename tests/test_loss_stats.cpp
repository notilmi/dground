#include <array>
#include <chrono>
#include <cstddef>

#include <boost/asio/io_context.hpp>
#include <boost/asio/steady_timer.hpp>
#include <gtest/gtest.h>

#include "dground/proto/telemetry.hpp"
#include "../src/ground/tracker.hpp"
#include "../src/ground/udp_receiver.hpp"
#include "../src/sim/drone_fleet.hpp"
#include "../src/sim/udp_sender.hpp"

namespace {

TEST(LossAndStatsTest, FivePercentDropReportedNearFivePercent) {
  boost::asio::io_context io;
  dground::ground::Tracker tracker;
  dground::ground::UdpReceiver receiver(
      io, 0,
      [&](const dground::proto::TelemetryView& view) {
        tracker.record(view.drone_id(), view.sequence());
      });
  receiver.start();
  const auto port = receiver.local_port();

  dground::sim::DroneFleet fleet(10);
  // Fixed seed for deterministic ~5% drop rate over 2,000 packets (200 ticks * 10 drones)
  dground::sim::UdpSender sender(io, "127.0.0.1", port, 0.05, 0.0, 12345);

  for (int tick = 0; tick < 200; ++tick) {
    fleet.step(0.05);
    for (std::size_t i = 0; i < fleet.size(); ++i) {
      std::array<std::byte, dground::proto::kTelemetrySize> buf{};
      ASSERT_TRUE(dground::proto::encode_telemetry(fleet.next_telemetry(i), buf));
      sender.send_packet(buf);
    }
  }

  boost::asio::steady_timer stop_timer(io, std::chrono::milliseconds(150));
  stop_timer.async_wait([&](const boost::system::error_code&) {
    receiver.stop();
    io.stop();
  });
  io.run();

  const auto totals = tracker.totals();
  const double reported_loss =
      static_cast<double>(totals.lost) /
      static_cast<double>(totals.accepted + totals.lost);

  EXPECT_GT(totals.lost, 0U);
  EXPECT_NEAR(reported_loss, 0.05, 0.025);
}

TEST(LossAndStatsTest, ReorderingProducesLatePackets) {
  boost::asio::io_context io;
  dground::ground::Tracker tracker;
  dground::ground::UdpReceiver receiver(
      io, 0,
      [&](const dground::proto::TelemetryView& view) {
        tracker.record(view.drone_id(), view.sequence());
      });
  receiver.start();
  const auto port = receiver.local_port();

  dground::sim::DroneFleet fleet(2);
  dground::sim::UdpSender sender(io, "127.0.0.1", port, 0.0, 0.25, 42);

  int ticks = 0;
  boost::asio::steady_timer tick_timer(io, std::chrono::milliseconds(10));
  std::function<void(const boost::system::error_code&)> on_tick;
  on_tick = [&](const boost::system::error_code& ec) {
    if (ec) return;
    fleet.step(0.05);
    for (std::size_t i = 0; i < fleet.size(); ++i) {
      std::array<std::byte, dground::proto::kTelemetrySize> buf{};
      ASSERT_TRUE(dground::proto::encode_telemetry(fleet.next_telemetry(i), buf));
      sender.send_packet(buf);
    }
    if (++ticks < 30) {
      tick_timer.expires_after(std::chrono::milliseconds(10));
      tick_timer.async_wait(on_tick);
    } else {
      tick_timer.expires_after(std::chrono::milliseconds(150));
      tick_timer.async_wait([&](const boost::system::error_code&) {
        receiver.stop();
        io.stop();
      });
    }
  };
  tick_timer.async_wait(on_tick);
  io.run();

  const auto totals = tracker.totals();
  EXPECT_GT(totals.late, 0U);
  EXPECT_EQ(totals.accepted, 60U);
}

}  // namespace
