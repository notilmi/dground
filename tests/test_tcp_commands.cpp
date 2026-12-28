#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/write.hpp>
#include <boost/beast/core/buffers_to_string.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/json.hpp>
#include <gtest/gtest.h>

#include "dground/proto/telemetry.hpp"
#include "../src/ground/cmd_router.hpp"
#include "../src/ground/tcp_cmd_client.hpp"
#include "../src/ground/ws_server.hpp"
#include "../src/sim/drone_fleet.hpp"
#include "../src/sim/tcp_cmd_server.hpp"

namespace {

TEST(TcpCommandsTest, EndToEndReturnHomeAndRejectedUnknownDrone) {
  boost::asio::io_context io;
  dground::sim::DroneFleet fleet(5);

  dground::sim::TcpCmdServer tcp_server(
      io, 0,
      [&](std::uint16_t drone_id, dground::proto::CommandCode code) {
        return fleet.apply_command(drone_id, code);
      });
  tcp_server.start();
  const auto tcp_port = tcp_server.local_port();

  std::unique_ptr<dground::ground::CmdRouter> router;
  dground::ground::WsServer ws_server(
      io, 0,
      [&](std::uint64_t sid, std::string_view text) {
        router->handle_ws_text(sid, text);
      });
  dground::ground::TcpCmdClient tcp_client(
      io, "127.0.0.1", tcp_port,
      [&](std::uint64_t sid, std::uint64_t rid, dground::ground::CommandStatus status) {
        router->handle_tcp_reply(sid, rid, status);
      });
  router = std::make_unique<dground::ground::CmdRouter>(ws_server, tcp_client);

  ws_server.start();
  tcp_client.start();
  const auto ws_port = ws_server.local_port();

  std::thread io_thread([&] { io.run(); });

  // Connect two WS clients; only client 1 sends commands.
  boost::asio::io_context c_io;
  boost::asio::ip::tcp::resolver resolver(c_io);
  boost::beast::websocket::stream<boost::asio::ip::tcp::socket> ws1(c_io);
  boost::beast::websocket::stream<boost::asio::ip::tcp::socket> ws2(c_io);
  boost::asio::connect(ws1.next_layer(), resolver.resolve("127.0.0.1", std::to_string(ws_port)));
  ws1.handshake("127.0.0.1:" + std::to_string(ws_port), "/");
  boost::asio::connect(ws2.next_layer(), resolver.resolve("127.0.0.1", std::to_string(ws_port)));
  ws2.handshake("127.0.0.1:" + std::to_string(ws_port), "/");

  // Wait briefly for TcpCmdClient to connect to TcpCmdServer
  std::this_thread::sleep_for(std::chrono::milliseconds(50));

  // 1. Valid return_home for drone 2
  ws1.text(true);
  const std::string_view req1 = R"({"requestId":17,"droneId":2,"command":"return_home"})";
  ws1.write(boost::asio::buffer(req1));

  boost::beast::flat_buffer buf;
  ws1.read(buf);
  ASSERT_TRUE(ws1.got_text());
  auto reply1 = boost::json::parse(boost::beast::buffers_to_string(buf.data())).as_object();
  EXPECT_EQ(reply1["requestId"].as_int64(), 17);
  EXPECT_EQ(reply1["status"].as_string(), "accepted");

  // Verify drone 2 switched to ReturningHome and sets kReturning flag
  const auto pkt = fleet.next_telemetry(2);
  EXPECT_NE(pkt.flags & dground::proto::TelemetryFlag::kReturning, 0U);

  // 2. Unknown drone 99 -> rejected
  buf.consume(buf.size());
  const std::string_view req2 = R"({"requestId":18,"droneId":99,"command":"hold"})";
  ws1.write(boost::asio::buffer(req2));
  ws1.read(buf);
  auto reply2 = boost::json::parse(boost::beast::buffers_to_string(buf.data())).as_object();
  EXPECT_EQ(reply2["requestId"].as_int64(), 18);
  EXPECT_EQ(reply2["status"].as_string(), "rejected");

  // Verify ws2 received nothing (no bytes available on socket)
  EXPECT_EQ(ws2.next_layer().available(), 0U);

  boost::beast::error_code ec;
  ws1.close(boost::beast::websocket::close_code::normal, ec);
  ws2.close(boost::beast::websocket::close_code::normal, ec);

  tcp_client.stop();
  tcp_server.stop();
  ws_server.stop();
  io.stop();
  io_thread.join();
}

TEST(TcpCommandsTest, TimesOutWhenServerDoesNotAck) {
  boost::asio::io_context io;
  // Silent TCP acceptor that accepts and reads but never replies
  boost::asio::ip::tcp::acceptor silent_acceptor(
      io, boost::asio::ip::tcp::endpoint(boost::asio::ip::tcp::v4(), 0));
  const auto tcp_port = silent_acceptor.local_endpoint().port();
  std::shared_ptr<boost::asio::ip::tcp::socket> held_socket;
  silent_acceptor.async_accept([&](const boost::system::error_code& ec,
                                   boost::asio::ip::tcp::socket sock) {
    if (!ec) {
      held_socket = std::make_shared<boost::asio::ip::tcp::socket>(std::move(sock));
    }
  });

  dground::ground::CommandStatus got_status = dground::ground::CommandStatus::Accepted;
  bool got_reply = false;
  dground::ground::TcpCmdClient client(
      io, "127.0.0.1", tcp_port,
      [&](std::uint64_t, std::uint64_t, dground::ground::CommandStatus status) {
        got_status = status;
        got_reply = true;
        io.stop();
      },
      std::chrono::milliseconds(100));
  client.start();

  boost::asio::steady_timer send_timer(io, std::chrono::milliseconds(30));
  send_timer.async_wait([&](const boost::system::error_code&) {
    client.send_command(1, 42, 0, dground::proto::CommandCode::Hold);
  });

  io.run();
  EXPECT_TRUE(got_reply);
  EXPECT_EQ(got_status, dground::ground::CommandStatus::Timeout);
}

TEST(TcpCommandsTest, ServerClosesConnectionWhenLengthNotSix) {
  boost::asio::io_context io;
  dground::sim::TcpCmdServer tcp_server(
      io, 0, [](std::uint16_t, dground::proto::CommandCode) { return true; });
  tcp_server.start();
  const auto port = tcp_server.local_port();

  boost::asio::ip::tcp::socket client(io);
  client.connect(boost::asio::ip::tcp::endpoint(
      boost::asio::ip::make_address("127.0.0.1"), port));

  // Send 2-byte big-endian length = 7 (invalid; spec requires closing connection)
  std::array<std::byte, 2> bad_len{std::byte{0x00}, std::byte{0x07}};
  boost::asio::write(client, boost::asio::buffer(bad_len));

  std::thread io_thread([&] { io.run(); });
  std::array<std::byte, 1> tmp{};
  boost::system::error_code ec;
  client.read_some(boost::asio::buffer(tmp), ec);
  EXPECT_TRUE(ec == boost::asio::error::eof ||
              ec == boost::asio::error::connection_reset);

  tcp_server.stop();
  io.stop();
  io_thread.join();
}

}  // namespace
