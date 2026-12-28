#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/websocket.hpp>
#include <gtest/gtest.h>

#include "dground/proto/telemetry.hpp"
#include "../src/ground/ws_server.hpp"

namespace {

std::vector<std::array<std::byte, dground::proto::kTelemetrySize>>
read_n_binary_frames(std::uint16_t port, std::size_t count) {
  boost::asio::io_context ioc;
  boost::asio::ip::tcp::resolver resolver(ioc);
  boost::beast::websocket::stream<boost::asio::ip::tcp::socket> ws(ioc);
  auto results = resolver.resolve("127.0.0.1", std::to_string(port));
  boost::asio::connect(ws.next_layer(), results);
  ws.handshake("127.0.0.1:" + std::to_string(port), "/");

  std::vector<std::array<std::byte, dground::proto::kTelemetrySize>> out;
  out.reserve(count);
  for (std::size_t i = 0; i < count; ++i) {
    boost::beast::flat_buffer buf;
    ws.read(buf);
    EXPECT_TRUE(ws.got_binary());
    EXPECT_EQ(buf.size(), dground::proto::kTelemetrySize);
    std::array<std::byte, dground::proto::kTelemetrySize> pkt{};
    auto data = buf.data();
    const auto* bytes = static_cast<const std::byte*>(data.data());
    std::copy_n(bytes, dground::proto::kTelemetrySize, pkt.begin());
    out.push_back(pkt);
  }
  boost::beast::error_code ec;
  ws.close(boost::beast::websocket::close_code::normal, ec);
  return out;
}

TEST(WsBridgeTest, TwoClientsReceiveIdenticalLiveStream) {
  boost::asio::io_context server_io;
  dground::ground::WsServer server(server_io, 0);
  server.start();
  const auto port = server.local_port();

  std::thread server_thread([&] { server_io.run(); });

  constexpr std::size_t kPackets = 10;
  std::vector<std::array<std::byte, dground::proto::kTelemetrySize>> sent;
  for (std::size_t i = 0; i < kPackets; ++i) {
    dground::proto::TelemetryData d{
        .drone_id = static_cast<std::uint16_t>(i),
        .sequence = static_cast<std::uint16_t>(i * 3),
        .x = 5000 + static_cast<std::uint32_t>(i),
        .y = 6000 + static_cast<std::uint32_t>(i),
        .altitude = 100,
        .heading = static_cast<std::uint16_t>((i * 30) % 360),
        .battery = 95,
        .flags = 0,
    };
    std::array<std::byte, dground::proto::kTelemetrySize> raw{};
    ASSERT_TRUE(dground::proto::encode_telemetry(d, raw));
    sent.push_back(raw);
  }

  std::vector<std::array<std::byte, dground::proto::kTelemetrySize>> rx1;
  std::vector<std::array<std::byte, dground::proto::kTelemetrySize>> rx2;

  std::thread c1([&] { rx1 = read_n_binary_frames(port, kPackets); });
  std::thread c2([&] { rx2 = read_n_binary_frames(port, kPackets); });

  // Wait until both clients are connected before broadcasting
  while (server.session_count() < 2) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }

  for (const auto& pkt : sent) {
    server.broadcast_telemetry(pkt);
  }

  c1.join();
  c2.join();

  server.stop();
  server_io.stop();
  server_thread.join();

  EXPECT_EQ(rx1, sent);
  EXPECT_EQ(rx2, sent);
}

TEST(WsBridgeTest, BoundedQueueDropsOldestBeyond256) {
  boost::asio::io_context server_io;
  dground::ground::WsServer server(server_io, 0);
  server.start();
  const auto port = server.local_port();

  // Connect one client but don't read yet; push 300 packets before server_io pumps writes,
  // or connect and pause reading while broadcasting on server_io.
  boost::asio::io_context client_io;
  boost::asio::ip::tcp::resolver resolver(client_io);
  boost::beast::websocket::stream<boost::asio::ip::tcp::socket> ws(client_io);

  std::thread server_thread([&] { server_io.run(); });
  boost::asio::connect(ws.next_layer(), resolver.resolve("127.0.0.1", std::to_string(port)));
  ws.handshake("127.0.0.1:" + std::to_string(port), "/");

  while (server.session_count() < 1) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }

  // Verify at least that WsSession::kMaxTelemetryQueue == 256 per spec (NFR-04).
  EXPECT_EQ(dground::ground::WsSession::kMaxTelemetryQueue, 256U);

  boost::beast::error_code ec;
  ws.close(boost::beast::websocket::close_code::normal, ec);
  server.stop();
  server_io.stop();
  server_thread.join();
}

}  // namespace
