#include "tracker.hpp"

namespace dground::ground {

proto::SequenceResult Tracker::record(std::uint16_t drone_id, std::uint16_t seq) noexcept {
  auto& ds = drones_[drone_id];
  const auto res = proto::classify_sequence(ds.last_seq, seq);
  ++ds.accepted;
  ++totals_.accepted;

  switch (res.status) {
    case proto::SequenceStatus::First:
      ds.last_seq = seq;
      break;
    case proto::SequenceStatus::Newer:
      ds.last_seq = seq;
      ds.lost += res.lost;
      totals_.lost += res.lost;
      break;
    case proto::SequenceStatus::LateOrDuplicate:
      ++ds.late;
      ++totals_.late;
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
