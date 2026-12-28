#include <array>
#include <chrono>
#include <cstddef>
#include <vector>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/udp.hpp>
#include <boost/asio/steady_timer.hpp>
#include <gtest/gtest.h>

#include "dground/proto/telemetry.hpp"
#include "../src/ground/udp_receiver.hpp"
#include "../src/sim/drone_fleet.hpp"
#include "../src/sim/udp_sender.hpp"

namespace {

TEST(UdpTelemetryTest, FleetMovesAndSendsValidPacketsToReceiver) {
  boost::asio::io_context io;
  std::vector<dground::proto::TelemetryData> received;
  std::size_t invalid_count = 0;

  dground::ground::UdpReceiver receiver(
      io, 0,
      [&](const dground::proto::TelemetryView& view) {
        received.push_back(view.to_data());
      },
      [&](dground::proto::TelemetryError) {
        ++invalid_count;
      });
  receiver.start();

  const auto port = receiver.local_port();
  dground::sim::DroneFleet fleet(5);
  dground::sim::UdpSender sender(io, "127.0.0.1", port);

  fleet.step(0.05);
  for (std::size_t i = 0; i < fleet.size(); ++i) {
    std::array<std::byte, dground::proto::kTelemetrySize> buf{};
    ASSERT_TRUE(dground::proto::encode_telemetry(fleet.next_telemetry(i), buf));
    sender.send_packet(buf);
  }

  // Also send an invalid 5-byte datagram and verify it is rejected & counted
  boost::asio::ip::udp::socket raw_sock(io, boost::asio::ip::udp::v4());
  std::array<std::byte, 5> bad_pkt{};
  raw_sock.send_to(boost::asio::buffer(bad_pkt),
                   boost::asio::ip::udp::endpoint(
                       boost::asio::ip::make_address("127.0.0.1"), port));

  boost::asio::steady_timer stop_timer(io, std::chrono::milliseconds(150));
  stop_timer.async_wait([&](const boost::system::error_code&) {
    receiver.stop();
    io.stop();
  });

  io.run();

  EXPECT_EQ(received.size(), 5U);
  EXPECT_EQ(receiver.accepted_count(), 5U);
  EXPECT_EQ(receiver.rejected_count(), 1U);
  EXPECT_EQ(invalid_count, 1U);
  for (std::size_t i = 0; i < received.size(); ++i) {
    EXPECT_EQ(received[i].drone_id, i);
    EXPECT_EQ(received[i].sequence, 0U);
    EXPECT_LE(received[i].heading, dground::proto::kMaxHeading);
    EXPECT_LE(received[i].battery, dground::proto::kMaxBattery);
  }
}

}  // namespace
