#include <array>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <print>
#include <string>
#include <string_view>

#include <boost/asio/io_context.hpp>
#include <boost/asio/signal_set.hpp>
#include <boost/asio/steady_timer.hpp>

#include "dground/proto/telemetry.hpp"
#include "drone_fleet.hpp"
#include "tcp_cmd_server.hpp"
#include "udp_sender.hpp"

namespace {

struct SimConfig {
  std::size_t drones = 50;
  double rate_hz = 20.0;
  std::string udp_host = "127.0.0.1";
  std::uint16_t udp_port = 9000;
  std::uint16_t tcp_port = 9001;
  double drop_rate = 0.0;
  double reorder_rate = 0.0;
  bool quiet = false;
};

SimConfig parse_args(int argc, char* argv[]) {
  SimConfig cfg;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    auto next = [&]() -> std::string_view {
      return (i + 1 < argc) ? std::string_view(argv[++i]) : std::string_view{};
    };
    if (arg == "--drones") {
      cfg.drones = std::stoul(std::string(next()));
    } else if (arg == "--rate") {
      cfg.rate_hz = std::stod(std::string(next()));
    } else if (arg == "--udp-host") {
      cfg.udp_host = std::string(next());
    } else if (arg == "--udp-port") {
      cfg.udp_port = static_cast<std::uint16_t>(std::stoul(std::string(next())));
    } else if (arg == "--tcp-port") {
      cfg.tcp_port = static_cast<std::uint16_t>(std::stoul(std::string(next())));
    } else if (arg == "--drop") {
      cfg.drop_rate = std::stod(std::string(next()));
    } else if (arg == "--reorder") {
      cfg.reorder_rate = std::stod(std::string(next()));
    } else if (arg == "--quiet") {
      cfg.quiet = true;
    }
  }
  if (cfg.rate_hz <= 0.0) cfg.rate_hz = 20.0;
  return cfg;
}

}  // namespace

int main(int argc, char* argv[]) {
  const auto cfg = parse_args(argc, argv);

  boost::asio::io_context io;
  dground::sim::DroneFleet fleet(cfg.drones);
  dground::sim::UdpSender sender(io, cfg.udp_host, cfg.udp_port,
                                 cfg.drop_rate, cfg.reorder_rate);
  dground::sim::TcpCmdServer tcp_server(
      io, cfg.tcp_port,
      [&](std::uint16_t drone_id, dground::proto::CommandCode code) {
        return fleet.apply_command(drone_id, code);
      });
  tcp_server.start();

  if (!cfg.quiet) {
    std::println("dground_sim started: drones={}, rate={} Hz, drop={:.1f}%, reorder={:.1f}%, udp={}:{}, tcp=:{}",
                 fleet.size(), cfg.rate_hz, cfg.drop_rate * 100.0,
                 cfg.reorder_rate * 100.0, cfg.udp_host, cfg.udp_port,
                 tcp_server.local_port());
  }

  const auto period = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
      std::chrono::duration<double>(1.0 / cfg.rate_hz));
  const double dt_seconds = 1.0 / cfg.rate_hz;

  boost::asio::steady_timer timer(io, period);
  std::function<void(const boost::system::error_code&)> on_tick;
  on_tick = [&](const boost::system::error_code& ec) {
    if (ec) return;

    fleet.step(dt_seconds);
    for (std::size_t i = 0; i < fleet.size(); ++i) {
      const auto data = fleet.next_telemetry(i);
      std::array<std::byte, dground::proto::kTelemetrySize> buf{};
      if (dground::proto::encode_telemetry(data, buf)) {
        sender.send_packet(buf);
      }
    }

    timer.expires_at(timer.expiry() + period);
    timer.async_wait(on_tick);
  };
  timer.async_wait(on_tick);

  boost::asio::signal_set signals(io, SIGINT, SIGTERM);
  signals.async_wait([&](const boost::system::error_code&, int) {
    timer.cancel();
    tcp_server.stop();
    io.stop();
  });

  io.run();
  return 0;
}
