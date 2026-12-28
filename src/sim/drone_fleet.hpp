#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "dground/proto/command.hpp"
#include "dground/proto/telemetry.hpp"

namespace dground::sim {

enum class DroneMode : std::uint8_t {
  Patrol,
  ReturningHome,
  Holding,
};

struct DroneState {
  std::uint16_t id = 0;
  std::uint16_t sequence = 0;
  double x = 5000.0;       // 0.1 m units (East)
  double y = 5000.0;       // 0.1 m units (North)
  double altitude = 50.0;  // metres
  double heading_deg = 0.0;
  double battery = 100.0;  // 0..100
  double orbit_radius = 500.0;
  double orbit_angle = 0.0;
  double angular_speed = 0.35;  // rad/s
  DroneMode mode = DroneMode::Patrol;
  std::uint8_t extra_flags = 0;
};

class DroneFleet {
 public:
  static constexpr double kHomeX = 5000.0;
  static constexpr double kHomeY = 5000.0;

  explicit DroneFleet(std::size_t count = 50);

  std::size_t size() const noexcept { return drones_.size(); }

  void step(double dt_seconds) noexcept;

  // Applies a command to `drone_id`. Returns false if `drone_id` is unknown.
  bool apply_command(std::uint16_t drone_id, proto::CommandCode code) noexcept;

  // Builds a TelemetryData snapshot for drone at index `idx` and advances its sequence.
  proto::TelemetryData next_telemetry(std::size_t idx) noexcept;

  const DroneState& state(std::size_t idx) const noexcept { return drones_[idx]; }

 private:
  std::vector<DroneState> drones_;
};

}  // namespace dground::sim
