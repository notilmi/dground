#include "tracker.hpp"

namespace dground::ground {

proto::SequenceResult Tracker::record(std::uint16_t drone_id, std::uint16_t seq) noexcept {
  auto& ds = drones_[drone_id];
  const auto res = proto::classify_sequence(ds.last_seq, seq);
  ++ds.accepted;
  total_accepted_.fetch_add(1, std::memory_order_relaxed);

  switch (res.status) {
    case proto::SequenceStatus::First:
      ds.last_seq = seq;
      break;
    case proto::SequenceStatus::Newer:
      ds.last_seq = seq;
      ds.lost += res.lost;
      total_lost_.fetch_add(res.lost, std::memory_order_relaxed);
      break;
    case proto::SequenceStatus::LateOrDuplicate:
      ++ds.late;
      total_late_.fetch_add(1, std::memory_order_relaxed);
      break;
  }
  return res;
}

std::optional<DroneStats> Tracker::drone_stats(std::uint16_t drone_id) const noexcept {
  if (auto it = drones_.find(drone_id); it != drones_.end()) {
    return it->second;
  }
  return std::nullopt;
}

}  // namespace dground::ground
