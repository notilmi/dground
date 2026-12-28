#pragma once

#include <atomic>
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

  AggregateStats totals() const noexcept {
    return {
        .accepted = total_accepted_.load(std::memory_order_relaxed),
        .lost = total_lost_.load(std::memory_order_relaxed),
        .late = total_late_.load(std::memory_order_relaxed),
    };
  }

  std::optional<DroneStats> drone_stats(std::uint16_t drone_id) const noexcept;

 private:
  std::unordered_map<std::uint16_t, DroneStats> drones_;
  std::atomic<std::uint64_t> total_accepted_{0};
  std::atomic<std::uint64_t> total_lost_{0};
  std::atomic<std::uint64_t> total_late_{0};
};

}  // namespace dground::ground
