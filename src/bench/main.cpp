#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <print>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/beast/core/flat_buffer.hpp>
#include <boost/beast/websocket.hpp>

#include "dground/proto/telemetry.hpp"
#include "../ground/tracker.hpp"
#include "../ground/udp_receiver.hpp"
#include "../ground/ws_server.hpp"
#include "../sim/drone_fleet.hpp"
#include "../sim/udp_sender.hpp"

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::uint32_t make_key(std::uint16_t drone_id, std::uint16_t seq) noexcept {
  return (static_cast<std::uint32_t>(drone_id) << 16) | seq;
}

}  // namespace

int main(int argc, char* argv[]) {
  std::size_t drones = 100;
  double rate_hz = 20.0;
  int duration_sec = 5;
  std::size_t ground_threads = 4;

  for (int i = 1; i < argc; ++i) {
    const std::string_view arg(argv[i]);
    auto next = [&]() -> std::string_view {
      return (i + 1 < argc) ? std::string_view(argv[++i]) : std::string_view{};
    };
    if (arg == "--drones") drones = std::stoul(std::string(next()));
    else if (arg == "--rate") rate_hz = std::stod(std::string(next()));
    else if (arg == "--duration") duration_sec = std::stoi(std::string(next()));
    else if (arg == "--threads") ground_threads = std::stoul(std::string(next()));
  }

  boost::asio::io_context ground_io;
  dground::ground::Tracker tracker;
  dground::ground::WsServer ws_server(ground_io, 0);
  dground::ground::UdpReceiver receiver(
      ground_io, 0,
      [&](const dground::proto::TelemetryView& view) {
        tracker.record(view.drone_id(), view.sequence());
        std::array<std::byte, dground::proto::kTelemetrySize> copy{};
        std::ranges::copy(view.raw(), copy.begin());
        ws_server.broadcast_telemetry(copy);
      });

  ws_server.start();
  receiver.start();
  const auto udp_port = receiver.local_port();
  const auto ws_port = ws_server.local_port();

  std::vector<std::jthread> ground_workers;
  for (std::size_t i = 0; i < ground_threads; ++i) {
    ground_workers.emplace_back([&] { ground_io.run(); });
  }

  // Connect WS client
  boost::asio::io_context client_io;
  boost::asio::ip::tcp::resolver resolver(client_io);
  boost::beast::websocket::stream<boost::asio::ip::tcp::socket> ws(client_io);
  boost::asio::connect(ws.next_layer(), resolver.resolve("127.0.0.1", std::to_string(ws_port)));
  ws.handshake("127.0.0.1:" + std::to_string(ws_port), "/");

  while (ws_server.session_count() < 1) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }

  const std::size_t total_ticks = static_cast<std::size_t>(rate_hz * duration_sec);
  const std::size_t expected_packets = drones * total_ticks;

  std::mutex ts_mutex;
  std::unordered_map<std::uint32_t, Clock::time_point> send_times;
  send_times.reserve(expected_packets);

  std::vector<double> latencies_ms;
  latencies_ms.reserve(expected_packets);
  std::atomic<std::size_t> ws_received{0};

  // Reader thread for WS client
  std::jthread ws_reader([&] {
    boost::beast::flat_buffer buf;
    while (ws_received.load(std::memory_order_relaxed) < expected_packets) {
      boost::beast::error_code ec;
      buf.consume(buf.size());
      ws.read(buf, ec);
      if (ec) break;
      const auto rx_time = Clock::now();
      const auto data = buf.data();
      const std::span<const std::byte> span(
          static_cast<const std::byte*>(data.data()), data.size());
      auto view = dground::proto::TelemetryView::parse(span);
      if (view.has_value()) {
        const auto key = make_key(view->drone_id(), view->sequence());
        Clock::time_point tx_time{};
        {
          std::lock_guard lock(ts_mutex);
          if (auto it = send_times.find(key); it != send_times.end()) {
            tx_time = it->second;
          }
        }
        if (tx_time != Clock::time_point{}) {
          const double ms =
              std::chrono::duration<double, std::milli>(rx_time - tx_time).count();
          latencies_ms.push_back(ms);
        }
      }
      ws_received.fetch_add(1, std::memory_order_relaxed);
    }
  });

  // Run simulator loop
  boost::asio::io_context sim_io;
  dground::sim::DroneFleet fleet(drones);
  dground::sim::UdpSender sender(sim_io, "127.0.0.1", udp_port);

  const auto period = std::chrono::duration_cast<Clock::duration>(
      std::chrono::duration<double>(1.0 / rate_hz));
  const double dt_seconds = 1.0 / rate_hz;

  std::size_t tick = 0;
  boost::asio::steady_timer timer(sim_io, period);
  std::function<void(const boost::system::error_code&)> on_tick;
  on_tick = [&](const boost::system::error_code& ec) {
    if (ec) return;
    fleet.step(dt_seconds);
    for (std::size_t i = 0; i < fleet.size(); ++i) {
      const auto pkt = fleet.next_telemetry(i);
      std::array<std::byte, dground::proto::kTelemetrySize> buf{};
      if (dground::proto::encode_telemetry(pkt, buf)) {
        {
          std::lock_guard lock(ts_mutex);
          send_times[make_key(pkt.drone_id, pkt.sequence)] = Clock::now();
        }
        sender.send_packet(buf);
      }
    }
    if (++tick < total_ticks) {
      timer.expires_at(timer.expiry() + period);
      timer.async_wait(on_tick);
    } else {
      sim_io.stop();
    }
  };
  timer.async_wait(on_tick);
  sim_io.run();

  // Wait up to 2s for remaining WS frames
  const auto deadline = Clock::now() + std::chrono::seconds(2);
  while (ws_received.load(std::memory_order_relaxed) < expected_packets &&
         Clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }

  boost::beast::error_code ec;
  ws.close(boost::beast::websocket::close_code::normal, ec);
  ws_reader.join();

  receiver.stop();
  ws_server.stop();
  ground_io.stop();
  for (auto& t : ground_workers) t.join();

  const auto totals = tracker.totals();
  std::ranges::sort(latencies_ms);
  auto pct = [&](double p) -> double {
    if (latencies_ms.empty()) return 0.0;
    const auto idx = std::min<std::size_t>(
        latencies_ms.size() - 1,
        static_cast<std::size_t>(p * static_cast<double>(latencies_ms.size())));
    return latencies_ms[idx];
  };

  std::println("=== dground_bench results ===");
  std::println("config: drones={}, rate={} Hz ({} pkt/s), duration={}s, ground_threads={}",
               drones, rate_hz, drones * rate_hz, duration_sec, ground_threads);
  std::println("sent={}, ground_accepted={}, ground_lost={}, ws_received={}",
               sender.sent_count(), totals.accepted, totals.lost, ws_received.load());
  std::println("latency_ms: min={:.3f}, p50={:.3f}, p95={:.3f}, p99={:.3f}, max={:.3f}",
               latencies_ms.empty() ? 0.0 : latencies_ms.front(),
               pct(0.50), pct(0.95), pct(0.99),
               latencies_ms.empty() ? 0.0 : latencies_ms.back());

  const bool nfr01_pass = (totals.lost == 0 && totals.accepted == expected_packets &&
                           ws_received.load() == expected_packets);
  const bool nfr02_pass = (pct(0.95) <= 100.0);
  std::println("NFR-01 (0 internal loss @ 2000 pkt/s): {}", nfr01_pass ? "PASS" : "FAIL");
  std::println("NFR-02 (p95 <= 100 ms): {}", nfr02_pass ? "PASS" : "FAIL");

  return (nfr01_pass && nfr02_pass) ? 0 : 1;
}
