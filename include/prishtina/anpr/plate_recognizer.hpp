#pragma once

#include "prishtina/core/types.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace prishtina {

struct PlateObservation {
  std::string text;
  double ocr_confidence{};  // normalized to [0, 1]
  double sharpness{};       // normalized to [0, 1]
  UtcTime timestamp_utc{};
  std::uint64_t frame_id{};
};

struct PlateRecognition {
  std::string text{"UNREADABLE"};
  double confidence{};
  std::size_t supporting_observations{};
  std::string status{"UNREADABLE"};
};

struct PlateProfile {
  std::string id;
  std::string pattern;
};

class PlateRecognizer {
 public:
  explicit PlateRecognizer(std::vector<PlateProfile> profiles,
                           std::size_t top_n = 12,
                           std::size_t minimum_support = 2,
                           double minimum_confidence = 0.5);
  static std::string normalize(const std::string& text);
  PlateRecognition vote(const std::vector<PlateObservation>& observations) const;

 private:
  bool valid(const std::string& text) const;
  std::vector<PlateProfile> profiles_;
  std::size_t top_n_;
  std::size_t minimum_support_;
  double minimum_confidence_;
};

}  // namespace prishtina
