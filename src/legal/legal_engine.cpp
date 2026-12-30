#include "prishtina/legal/legal_engine.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

namespace prishtina {
using json=nlohmann::json;

bool LegalEngine::load_rules_file(const std::string& path,std::string& error) {
  std::ifstream input(path); if(!input){error="cannot open legal rules: "+path;return false;}
  try {
    const auto root=json::parse(input);
    if(root.value("schema_version",0)!=1||!root.value("require_verified_provision",false)||
       !root.value("require_human_review",false)||!root.value("technical_thresholds_are_not_legal_findings",false)) {
      error="legal rules must be schema v1 and require verified provisions and human review";return false;
    }
    std::vector<Mapping> loaded;
    for(const auto& item:root.at("mappings")) {
      Mapping m; m.event_type=item.value("technical_event_type",std::string{});
      m.zone_type=item.value("zone_type",std::string{}); m.version_id=item.value("legal_version_id",std::string{});
      m.provision_id=item.value("provision_id",std::string{});
      m.status=item.value("verification_status",std::string("LEGAL_REFERENCE_UNVERIFIED"));
      m.summary=item.value("verified_summary",std::string{});
      m.fine_verified=item.value("fine_verification_status",std::string{})=="VERIFIED";
      m.fine=item.value("fine_display_value",std::string{});
      if(m.status=="VERIFIED"&&(m.event_type.empty()||m.version_id.empty()||m.provision_id.empty())) {
        error="verified legal mapping lacks event, version, or provision identity";return false;
      }
      if(!m.fine_verified) m.fine.clear();
      loaded.push_back(std::move(m));
    }
    mappings_=std::move(loaded); error.clear(); return true;
  } catch(const std::exception& ex) {error=std::string("invalid legal rules JSON: ")+ex.what();return false;}
}

LegalAssessment LegalEngine::assess(const ViolationCandidate& candidate,
    const std::string& zone_type,UtcTime) const {
  const std::string event=candidate.type==ViolationType::PotentialNoParking?"NO_PARKING":"BUS_LANE";
  for(const auto& mapping:mappings_) if(mapping.event_type==event&&mapping.zone_type==zone_type&&mapping.status=="VERIFIED") {
    LegalAssessment result; result.status="POTENTIAL_BASIS_VERIFIED";
    result.legal_version_id=mapping.version_id; result.provision_id=mapping.provision_id;
    result.summary=mapping.summary; result.fine_displayable=mapping.fine_verified&&!mapping.fine.empty();
    result.fine_amount=result.fine_displayable?mapping.fine:std::string{}; return result;
  }
  LegalAssessment result; result.summary="No verified applicable legal mapping is configured.";
  return result;
}

}  // namespace prishtina
