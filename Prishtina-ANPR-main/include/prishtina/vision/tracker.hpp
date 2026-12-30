#pragma once

#include "prishtina/core/types.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace prishtina {

struct TrackerConfig {
  double min_iou{0.25};
  std::size_t max_missing_frames{8};
  std::size_t history_limit{128};
};

class IouTracker {
 public:
  explicit IouTracker(TrackerConfig config = {});
  std::vector<TrackedVehicle> update(const std::vector<Detection>& detections, UtcTime now,
                                     int image_width = 1, int image_height = 1);
  const std::vector<TrackedVehicle>& tracks() const noexcept { return tracks_; }
 private:
  TrackerConfig config_;
  std::uint64_t next_id_{1};
  std::vector<TrackedVehicle> tracks_;
  std::vector<std::size_t> missed_frames_;
};

double intersection_over_union(const BoundingBox& a, const BoundingBox& b);

}  // namespace prishtina
