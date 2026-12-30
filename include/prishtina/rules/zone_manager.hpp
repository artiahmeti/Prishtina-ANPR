#pragma once

#include "prishtina/core/types.hpp"
#include <string>
#include <unordered_map>
#include <vector>

namespace prishtina {

class PolygonGeometry {
 public:
  explicit PolygonGeometry(std::vector<Point2d> vertices = {});
  bool valid(std::string* reason = nullptr) const;
  bool contains(Point2d point) const;
  const std::vector<Point2d>& vertices() const noexcept { return vertices_; }
 private:
  std::vector<Point2d> vertices_;
};

struct Zone {
  std::string zone_id;
  std::string camera_id;
  int calibration_width{};
  int calibration_height{};
  ZoneType type{ZoneType::NoParking};
  PolygonGeometry polygon;
  bool enabled{true};
  double dwell_seconds{30.0};
  double stationary_pixel_threshold{8.0};
  double min_track_confidence{0.6};
  double min_observation_duration_seconds{10.0};
  double cooldown_seconds{120.0};
  std::size_t min_violation_frames{5};
  double min_occupancy_seconds{1.0};
  double max_observation_gap_seconds{5.0};
};

class ZoneManager {
 public:
  bool load_json_file(const std::string& path, std::string& error);
  bool load_json_text(const std::string& json, std::string& error);
  std::vector<Zone> zones_for_camera(const std::string& camera_id) const;
  const Zone* find(const std::string& zone_id) const;
 private:
  std::vector<Zone> zones_;
  std::unordered_map<std::string, std::size_t> by_id_;
};

class WhitelistManager {
 public:
  void add(std::string normalized_plate, std::string zone_id,
           VehicleClass vehicle_class, UtcTime valid_from, UtcTime valid_to);
  bool authorized(std::string plate, const std::string& zone_id,
                  VehicleClass vehicle_class, UtcTime at) const;
  static std::string normalize_plate(std::string value);
 private:
  struct Entry { std::string plate; std::string zone; VehicleClass vehicle_class;
                 UtcTime from; UtcTime to; };
  std::vector<Entry> entries_;
};

}  // namespace prishtina
