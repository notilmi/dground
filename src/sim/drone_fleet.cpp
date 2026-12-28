#include "drone_fleet.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace dground::sim {

namespace {
constexpr double kTwoPi = 2.0 * std::numbers::pi;
constexpr double kRadToDeg = 180.0 / std::numbers::pi;
constexpr double kReturnSpeed = 120.0;  // 12 m/s = 120 (0.1m/s)
}  // namespace

DroneFleet::DroneFleet(std::size_t count) {
  count = std::clamp<std::size_t>(count, 1, 100);
  drones_.reserve(count);

  for (std::size_t i = 0; i < count; ++i) {
    DroneState d;
    d.id = static_cast<std::uint16_t>(i);
    d.orbit_radius = 400.0 + static_cast<double>((i % 10) * 180);
    d.orbit_angle = (kTwoPi * static_cast<double>(i)) / static_cast<double>(count);
    d.angular_speed = (i % 2 == 0 ? 1.0 : -1.0) * (0.20 + 0.03 * static_cast<double>(i % 7));
    d.x = kHomeX + d.orbit_radius * std::cos(d.orbit_angle);
    d.y = kHomeY + d.orbit_radius * std::sin(d.orbit_angle);
    d.altitude = 30.0 + static_cast<double>((i % 12) * 10);
    d.battery = 100.0 - static_cast<double>(i % 15);
    d.heading_deg = 0.0;
    drones_.push_back(d);
  }
}

void DroneFleet::step(double dt_seconds) noexcept {
  for (auto& d : drones_) {
    // Gentle battery drain (~0.05%/s, wraps or floors at 5% so drones stay valid)
    d.battery = std::max(5.0, d.battery - 0.05 * dt_seconds);

    if (d.mode == DroneMode::Holding) {
      continue;
    }

    if (d.mode == DroneMode::ReturningHome) {
      const double dx = kHomeX - d.x;
      const double dy = kHomeY - d.y;
      const double dist = std::hypot(dx, dy);
      if (dist <= kReturnSpeed * dt_seconds || dist < 10.0) {
        d.x = kHomeX;
        d.y = kHomeY;
        d.mode = DroneMode::Holding;
      } else {
        const double vx = (dx / dist) * kReturnSpeed;
        const double vy = (dy / dist) * kReturnSpeed;
        d.x += vx * dt_seconds;
        d.y += vy * dt_seconds;
        // Clockwise from north: atan2(east, north)
        double hdg = std::atan2(vx, vy) * kRadToDeg;
        if (hdg < 0.0) hdg += 360.0;
        d.heading_deg = hdg;
      }
      continue;
    }

    // Patrol: circular orbit around home
    d.orbit_angle += d.angular_speed * dt_seconds;
    if (d.orbit_angle >= kTwoPi) d.orbit_angle -= kTwoPi;
    if (d.orbit_angle < 0.0) d.orbit_angle += kTwoPi;

    const double prev_x = d.x;
    const double prev_y = d.y;
    d.x = std::clamp(kHomeX + d.orbit_radius * std::cos(d.orbit_angle),
                     0.0, static_cast<double>(proto::kMaxXY));
    d.y = std::clamp(kHomeY + d.orbit_radius * std::sin(d.orbit_angle),
                     0.0, static_cast<double>(proto::kMaxXY));

    const double dx = d.x - prev_x;
    const double dy = d.y - prev_y;
    if (std::hypot(dx, dy) > 1e-6) {
      double hdg = std::atan2(dx, dy) * kRadToDeg;
      if (hdg < 0.0) hdg += 360.0;
      d.heading_deg = hdg;
    }
  }
}

bool DroneFleet::apply_command(std::uint16_t drone_id, proto::CommandCode code) noexcept {
  if (drone_id >= drones_.size()) {
    return false;
  }
  auto& d = drones_[drone_id];
  switch (code) {
    case proto::CommandCode::ReturnHome:
      d.mode = DroneMode::ReturningHome;
      return true;
    case proto::CommandCode::Hold:
      d.mode = DroneMode::Holding;
      return true;
    case proto::CommandCode::Resume:
      d.mode = DroneMode::Patrol;
      return true;
  }
  return false;
}

proto::TelemetryData DroneFleet::next_telemetry(std::size_t idx) noexcept {
  auto& d = drones_[idx];

  std::uint8_t flags = d.extra_flags;
  if (d.mode == DroneMode::ReturningHome) {
    flags |= proto::TelemetryFlag::kReturning;
  } else if (d.mode == DroneMode::Holding) {
    flags |= proto::TelemetryFlag::kHolding;
  }
  if (d.battery < 20.0) {
    flags |= proto::TelemetryFlag::kLowBattery;
  }

  const auto heading_int = static_cast<std::uint16_t>(
      static_cast<std::uint16_t>(std::lround(d.heading_deg)) % 360U);
  const auto battery_int = static_cast<std::uint8_t>(
      std::clamp<long>(std::lround(d.battery), 0, proto::kMaxBattery));

  proto::TelemetryData pkt{
      .version = proto::kProtocolVersion,
      .message_type = proto::kMsgTypeTelemetry,
      .drone_id = d.id,
      .sequence = d.sequence,
      .x = static_cast<std::uint32_t>(
          std::clamp<long long>(std::llround(d.x), 0, proto::kMaxXY)),
      .y = static_cast<std::uint32_t>(
          std::clamp<long long>(std::llround(d.y), 0, proto::kMaxXY)),
      .altitude = static_cast<std::uint16_t>(
          std::clamp<long>(std::lround(d.altitude), 0, proto::kMaxAltitude)),
      .heading = heading_int,
      .battery = battery_int,
      .flags = flags,
  };

  d.sequence = static_cast<std::uint16_t>(d.sequence + 1U);
  return pkt;
}

}  // namespace dground::sim
