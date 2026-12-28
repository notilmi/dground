#include <algorithm>
#include <array>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <print>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <boost/asio/io_context.hpp>
#include <boost/asio/signal_set.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/beast/version.hpp>
#include <boost/json.hpp>

#include "cmd_router.hpp"
#include "dground/proto/telemetry.hpp"
#include "tcp_cmd_client.hpp"
#include "tracker.hpp"
#include "udp_receiver.hpp"
#include "ws_server.hpp"

namespace {

struct GroundConfig {
  std::uint16_t udp_port = 9000;
  std::string tcp_host = "127.0.0.1";
  std::uint16_t tcp_port = 9001;
  std::uint16_t ws_port = 9002;
  std::size_t threads = 1;
  int stats_interval_sec = 2;
  bool print_telemetry = false;
};

GroundConfig parse_args(int argc, char* argv[]) {
  GroundConfig cfg;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    auto next = [&]() -> std::string_view {
      return (i + 1 < argc) ? std::string_view(argv[++i]) : std::string_view{};
    };
    if (arg == "--udp-port") {
      cfg.udp_port = static_cast<std::uint16_t>(std::stoul(std::string(next())));
    } else if (arg == "--tcp-host") {
      cfg.tcp_host = std::string(next());
    } else if (arg == "--tcp-port") {
      cfg.tcp_port = static_cast<std::uint16_t>(std::stoul(std::string(next())));
    } else if (arg == "--ws-port") {
      cfg.ws_port = static_cast<std::uint16_t>(std::stoul(std::string(next())));
    } else if (arg == "--threads") {
      cfg.threads = std::stoul(std::string(next()));
    } else if (arg == "--stats-interval") {
      cfg.stats_interval_sec = std::stoi(std::string(next()));
    } else if (arg == "--print-telemetry") {
      cfg.print_telemetry = true;
    }
  }
  if (cfg.threads == 0) cfg.threads = 1;
  return cfg;
}

}  // namespace

int main(int argc, char* argv[]) {
  const auto cfg = parse_args(argc, argv);

  boost::asio::io_context io;
  dground::ground::Tracker tracker;

  std::unique_ptr<dground::ground::CmdRouter> router;
  dground::ground::WsServer ws_server(
      io, cfg.ws_port,
      [&](std::uint64_t session_id, std::string_view text) {
        if (router) router->handle_ws_text(session_id, text);
      });

  dground::ground::TcpCmdClient tcp_client(
      io, cfg.tcp_host, cfg.tcp_port,
      [&](std::uint64_t session_id, std::uint64_t request_id,
          dground::ground::CommandStatus status) {
        if (router) router->handle_tcp_reply(session_id, request_id, status);
      });

  std::unique_ptr<dground::ground::UdpReceiver> receiver;
  auto stats_json = [&]() -> std::string {
    const auto totals = tracker.totals();
    boost::json::object obj;
    obj["type"] = "stats";
    obj["accepted"] = totals.accepted;
    obj["rejected"] = receiver ? receiver->rejected_count() : 0ULL;
    obj["lost"] = totals.lost;
    obj["late"] = totals.late;
    return boost::json::serialize(obj);
  };

  router = std::make_unique<dground::ground::CmdRouter>(ws_server, tcp_client, stats_json);

  receiver = std::make_unique<dground::ground::UdpReceiver>(
      io, cfg.udp_port,
      [&](const dground::proto::TelemetryView& view) {
        tracker.record(view.drone_id(), view.sequence());
        if (cfg.print_telemetry) {
          std::println(
              "drone={} seq={} pos=({}, {}) alt={}m hdg={}deg bat={}% flags=0x{:X}",
              view.drone_id(), view.sequence(), view.x(), view.y(),
              view.altitude(), view.heading(), view.battery(), view.flags());
        }
        // Forward valid packets (including late packets per spec FR-04/FR-05).
        std::array<std::byte, dground::proto::kTelemetrySize> copy{};
        std::ranges::copy(view.raw(), copy.begin());
        ws_server.broadcast_telemetry(copy);
      });

  ws_server.start();
  tcp_client.start();
  receiver->start();
  std::println("dground_ground started (beast {}, threads={}): udp=:{} ws=:{} tcp={}:{}",
               BOOST_BEAST_VERSION, cfg.threads, receiver->local_port(),
               ws_server.local_port(), cfg.tcp_host, cfg.tcp_port);

  boost::asio::steady_timer stats_timer(io);
  std::function<void(const boost::system::error_code&)> on_stats;
  if (cfg.stats_interval_sec > 0) {
    on_stats = [&](const boost::system::error_code& ec) {
      if (ec) return;
      const auto totals = tracker.totals();
      const auto denom = totals.accepted + totals.lost;
      const double loss_pct =
          (denom > 0) ? (100.0 * static_cast<double>(totals.lost) / static_cast<double>(denom))
                      : 0.0;
      std::println("[stats] accepted={} rejected={} lost={} ({:.2f}%) late={} ws_clients={}",
                   totals.accepted, receiver->rejected_count(),
                   totals.lost, loss_pct, totals.late, ws_server.session_count());
      stats_timer.expires_after(std::chrono::seconds(cfg.stats_interval_sec));
      stats_timer.async_wait(on_stats);
    };
    stats_timer.expires_after(std::chrono::seconds(cfg.stats_interval_sec));
    stats_timer.async_wait(on_stats);
  }

  boost::asio::signal_set signals(io, SIGINT, SIGTERM);
  signals.async_wait([&](const boost::system::error_code&, int) {
    stats_timer.cancel();
    receiver->stop();
    tcp_client.stop();
    ws_server.stop();
    io.stop();
  });

  std::vector<std::jthread> workers;
  workers.reserve(cfg.threads > 1 ? cfg.threads - 1 : 0);
  for (std::size_t i = 1; i < cfg.threads; ++i) {
    workers.emplace_back([&] { io.run(); });
  }
  io.run();
  return 0;
}
