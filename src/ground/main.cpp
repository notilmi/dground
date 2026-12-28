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
#include <boost/beast/version.hpp>

#include "dground/proto/telemetry.hpp"
#include "udp_receiver.hpp"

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
  dground::ground::UdpReceiver receiver(
      io, cfg.udp_port,
      [&](const dground::proto::TelemetryView& view) {
        if (cfg.print_telemetry) {
          std::println(
              "drone={} seq={} pos=({}, {}) alt={}m hdg={}deg bat={}% flags=0x{:X}",
              view.drone_id(), view.sequence(), view.x(), view.y(),
              view.altitude(), view.heading(), view.battery(), view.flags());
        }
      });

  receiver.start();
  std::println("dground_ground started (beast {}): udp=:{}",
               BOOST_BEAST_VERSION, receiver.local_port());

  boost::asio::steady_timer stats_timer(io);
  std::function<void(const boost::system::error_code&)> on_stats;
  if (cfg.stats_interval_sec > 0) {
    on_stats = [&](const boost::system::error_code& ec) {
      if (ec) return;
      std::println("[stats] accepted={} rejected={}",
                   receiver.accepted_count(), receiver.rejected_count());
      stats_timer.expires_after(std::chrono::seconds(cfg.stats_interval_sec));
      stats_timer.async_wait(on_stats);
    };
    stats_timer.expires_after(std::chrono::seconds(cfg.stats_interval_sec));
    stats_timer.async_wait(on_stats);
  }

  boost::asio::signal_set signals(io, SIGINT, SIGTERM);
  signals.async_wait([&](const boost::system::error_code&, int) {
    stats_timer.cancel();
    receiver.stop();
    io.stop();
  });

  io.run();
  return 0;
}
