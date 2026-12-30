#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace prishtina {

using UtcTime = std::chrono::system_clock::time_point;

struct Point2d { double x{}; double y{}; };
struct BoundingBox { double x{}; double y{}; double width{}; double height{}; };

enum class VehicleClass { Car, Truck, Bus, Motorcycle, Unknown };
enum class ZoneType { NoParking, BusLane, Whitelist };
enum class ViolationType { PotentialNoParking, PotentialBusLane };

struct Frame {
  std::string camera_id;
  std::uint64_t frame_id{};
  UtcTime capture_time_utc{};
  UtcTime received_time_utc{};
  bool capture_time_trusted{false};
  int width{};
  int height{};
  int channels{3};
  std::vector<std::uint8_t> pixels;
};

struct Detection {
  BoundingBox box;
  VehicleClass vehicle_class{VehicleClass::Unknown};
  double confidence{};
  std::string model_version;
};

struct TrackObservation { UtcTime time_utc; Point2d representative_point; };

struct TrackedVehicle {
  std::uint64_t track_id{};
  BoundingBox box;
  VehicleClass vehicle_class{VehicleClass::Unknown};
  std::string recognized_plate;
  double confidence{};
  UtcTime first_seen_utc{};
  UtcTime last_seen_utc{};
  bool currently_observed{false};
  int image_width{};
  int image_height{};
  std::vector<TrackObservation> history;
};

struct ViolationCandidate {
  std::string event_id;
  std::string camera_id;
  std::string zone_id;
  ViolationType type{ViolationType::PotentialNoParking};
  std::uint64_t track_id{};
  UtcTime occurred_at_utc{};
  double dwell_duration_seconds{};
  double technical_confidence{};
  std::string legal_assessment_status{"LEGAL_REFERENCE_UNVERIFIED"};
  std::string legal_reference_id;
};

inline Point2d representative_point(const BoundingBox& box) {
  return {box.x + box.width * 0.5, box.y + box.height * 0.8};
}

}  // namespace prishtina
