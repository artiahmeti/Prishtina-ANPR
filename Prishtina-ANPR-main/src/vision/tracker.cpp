#include "prishtina/vision/tracker.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace prishtina {

double intersection_over_union(const BoundingBox& a, const BoundingBox& b) {
  const double left=std::max(a.x,b.x), top=std::max(a.y,b.y);
  const double right=std::min(a.x+a.width,b.x+b.width), bottom=std::min(a.y+a.height,b.y+b.height);
  const double intersection=std::max(0.0,right-left)*std::max(0.0,bottom-top);
  const double union_area=std::max(0.0,a.width)*std::max(0.0,a.height)+
                          std::max(0.0,b.width)*std::max(0.0,b.height)-intersection;
  return union_area > 0.0 ? intersection/union_area : 0.0;
}

IouTracker::IouTracker(TrackerConfig config) : config_(config) {
  if(!std::isfinite(config_.min_iou)||config_.min_iou<0||config_.min_iou>1||config_.history_limit==0)
    throw std::invalid_argument("invalid tracker configuration");
}
std::vector<TrackedVehicle> IouTracker::update(const std::vector<Detection>& detections,
    UtcTime now, int image_width, int image_height) {
  std::vector<bool> used(detections.size(), false);
  for (std::size_t ti=0; ti<tracks_.size(); ++ti) {
    double best=config_.min_iou; std::size_t best_i=detections.size();
    for (std::size_t di=0; di<detections.size(); ++di) {
      if (used[di]) continue;
      const double score=intersection_over_union(tracks_[ti].box,detections[di].box);
      const bool compatible=tracks_[ti].vehicle_class==VehicleClass::Unknown ||
                            detections[di].vehicle_class==VehicleClass::Unknown ||
                            tracks_[ti].vehicle_class==detections[di].vehicle_class;
      if (compatible && score > best) { best=score; best_i=di; }
    }
    if (best_i < detections.size()) {
      const Detection& d=detections[best_i]; used[best_i]=true;
      auto& track=tracks_[ti]; track.box=d.box; track.vehicle_class=d.vehicle_class;
      track.confidence=d.confidence; track.last_seen_utc=now; track.currently_observed=true;
      track.image_width=image_width; track.image_height=image_height;
      track.history.push_back({now,representative_point(d.box)});
      if (track.history.size()>config_.history_limit) track.history.erase(track.history.begin());
      missed_frames_[ti]=0;
    } else { tracks_[ti].currently_observed=false; ++missed_frames_[ti]; }
  }
  for (std::size_t di=0; di<detections.size(); ++di) if (!used[di]) {
    const auto& d=detections[di];
    TrackedVehicle track;
    track.track_id=next_id_++; track.box=d.box; track.vehicle_class=d.vehicle_class;
    track.confidence=d.confidence; track.first_seen_utc=now; track.last_seen_utc=now;
    track.currently_observed=true; track.image_width=image_width; track.image_height=image_height;
    track.history.push_back({now,representative_point(d.box)});
    tracks_.push_back(std::move(track)); missed_frames_.push_back(0);
  }
  for (std::size_t i=tracks_.size(); i>0; --i) {
    if (missed_frames_[i-1]>config_.max_missing_frames) {
      tracks_.erase(tracks_.begin()+static_cast<std::ptrdiff_t>(i-1));
      missed_frames_.erase(missed_frames_.begin()+static_cast<std::ptrdiff_t>(i-1));
    }
  }
  return tracks_;
}

}  // namespace prishtina
