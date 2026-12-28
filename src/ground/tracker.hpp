#pragma once

#include <cstdint>
#include <optional>
#include <unordered_map>

#include "dground/proto/sequence.hpp"

namespace dground::ground {

struct DroneStats {
  std::optional<std::uint16_t> last_seq;
  std::uint64_t accepted = 0;
  std::uint64_t lost = 0;
  std::uint64_t late = 0;
};

struct AggregateStats {
  std::uint64_t accepted = 0;
  std::uint64_t lost = 0;
  std::uint64_t late = 0;
};

class Tracker {
 public:
  proto::SequenceResult record(std::uint16_t drone_id, std::uint16_t seq) noexcept;

  AggregateStats totals() const noexcept { return totals_; }
  std::optional<DroneStats> drone_stats(std::uint16_t drone_id) const noexcept;

 private:
  std::unordered_map<std::uint16_t, DroneStats> drones_;
  AggregateStats totals_;
};

}  // namespace dground::ground
