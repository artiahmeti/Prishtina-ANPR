#pragma once

#include "prishtina/core/types.hpp"
#include <string>
#include <unordered_map>
#include <vector>

namespace prishtina {

struct LegalAssessment {
  std::string status{"LEGAL_REFERENCE_UNVERIFIED"};
  std::string legal_version_id;
  std::string provision_id;
  std::string summary;
  bool fine_displayable{false};
  std::string fine_amount;
};

class LegalEngine {
 public:
  bool load_rules_file(const std::string& path, std::string& error);
  LegalAssessment assess(const ViolationCandidate& candidate,
                         const std::string& zone_type,
                         UtcTime event_time) const;
 private:
  struct Mapping { std::string event_type; std::string zone_type;
    std::string version_id; std::string provision_id; std::string status;
    std::string summary; bool fine_verified{false}; std::string fine; };
  std::vector<Mapping> mappings_;
};

}  // namespace prishtina
