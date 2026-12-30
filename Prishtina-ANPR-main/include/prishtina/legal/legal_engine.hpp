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
  std::string official_source_url;
  std::string legal_act_name;
  std::string legal_act_number;
  std::string article_number;
  std::string verified_at_utc;
  bool fine_displayable{false};
  std::string fine_amount;
  std::string fine_currency;
};
struct LegalContext { std::vector<std::string> observed_exception_codes; };

class LegalEngine {
 public:
  bool load_rules_file(const std::string& path, std::string& error);
  LegalAssessment assess(const ViolationCandidate& candidate,
                         const std::string& zone_type,
                         UtcTime event_time,
                         const LegalContext& context = {}) const;
 private:
  struct Mapping { std::string event_type; std::string zone_type;
    std::string version_id; std::string provision_id; std::string status;
    std::string summary; std::string source_url; std::string act_name; std::string act_number;
    std::string article_number; std::string verified_at_utc; std::string valid_from_utc;
    std::string valid_to_utc; bool fine_verified{false}; std::string fine;
    std::string fine_currency; std::string fine_from_utc; std::string fine_to_utc; };
  struct Exception { std::string code; std::vector<std::string> event_types;
    std::string version_id; std::string provision_id; std::string status;
    std::string summary; std::string source_url; std::string verified_at_utc;
    std::string valid_from_utc; std::string valid_to_utc; };
  std::vector<Mapping> mappings_;
  std::vector<Exception> exceptions_;
};

}  // namespace prishtina
