#pragma once

#include "prishtina/core/types.hpp"
#include "prishtina/rules/zone_manager.hpp"
#include <unordered_map>
#include <vector>

namespace prishtina {

class NoParkingRule {
 public:
  std::vector<ViolationCandidate> evaluate(const Zone& zone,
      const TrackedVehicle& track, const std::string& camera_id);
  void reset_track(std::uint64_t track_id);
  void reset(const std::string& zone_id, std::uint64_t track_id);
 private:
  struct State { UtcTime stationary_since{}; Point2d baseline{}; UtcTime last_observation{}; bool emitted{false}; };
  std::unordered_map<std::string, State> states_;
  std::unordered_map<std::string, UtcTime> last_emitted_;
};

class BusLaneRule {
 public:
  std::vector<ViolationCandidate> evaluate(const Zone& zone,
      const TrackedVehicle& track, const std::string& camera_id);
  void reset(const std::string& zone_id, std::uint64_t track_id);
 private:
  struct Occupancy { std::size_t frames{}; UtcTime first{}; UtcTime last_observation{}; bool emitted{false}; };
  std::unordered_map<std::string, Occupancy> occupancy_;
};

class ViolationEngine {
 public:
  explicit ViolationEngine(const ZoneManager& zones) : zones_(zones) {}
  WhitelistManager& whitelist() noexcept { return whitelist_; }
  std::vector<ViolationCandidate> update(const std::string& camera_id,
      const std::vector<TrackedVehicle>& tracks, int image_width, int image_height);
 private:
  const ZoneManager& zones_;
  NoParkingRule no_parking_;
  BusLaneRule bus_lane_;
  WhitelistManager whitelist_;
};

}  // namespace prishtina
