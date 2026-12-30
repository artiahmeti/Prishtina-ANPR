#include "prishtina/legal/legal_engine.hpp"

#include <fstream>
#include <algorithm>
#include <nlohmann/json.hpp>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace prishtina {
using json=nlohmann::json;
namespace {
std::string utc_iso(UtcTime time){const auto seconds=std::chrono::time_point_cast<std::chrono::seconds>(time);const auto value=std::chrono::system_clock::to_time_t(seconds);std::tm utc{};gmtime_r(&value,&utc);std::ostringstream out;out<<std::put_time(&utc,"%Y-%m-%dT%H:%M:%SZ");return out.str();}
bool iso_utc(const std::string& text){return text.size()==20&&text[4]=='-'&&text[7]=='-'&&text[10]=='T'&&text[13]==':'&&text[16]==':'&&text[19]=='Z';}
bool url_is_official(const std::string& url){return url.starts_with("https://gzk.rks-gov.net/");}
}

bool LegalEngine::load_rules_file(const std::string& path,std::string& error) {
  std::ifstream input(path); if(!input){error="cannot open legal rules: "+path;return false;}
  try {
    const auto root=json::parse(input);
    if(root.value("schema_version",0)!=1||!root.value("require_verified_provision",false)||
       !root.value("require_human_review",false)||!root.value("technical_thresholds_are_not_legal_findings",false)) {
      error="legal rules must be schema v1 and require verified provisions and human review";return false;
    }
    std::vector<Mapping> loaded;
    std::vector<Exception> loaded_exceptions;
    for(const auto& item:root.at("mappings")) {
      Mapping m; m.event_type=item.value("technical_event_type",std::string{});
      m.zone_type=item.value("zone_type",std::string{}); m.version_id=item.value("legal_version_id",std::string{});
      m.provision_id=item.value("provision_id",std::string{});
      m.status=item.value("verification_status",std::string("LEGAL_REFERENCE_UNVERIFIED"));
      m.summary=item.value("verified_summary",std::string{});
      m.source_url=item.value("official_source_url",std::string{});
      m.act_name=item.value("legal_act_name",std::string{});
      m.act_number=item.value("legal_act_number",std::string{});
      m.article_number=item.value("article_number",std::string{});
      m.verified_at_utc=item.value("verified_at_utc",std::string{});
      m.valid_from_utc=item.value("valid_from_utc",std::string{});
      m.valid_to_utc=item.value("valid_to_utc",std::string{});
      m.fine_verified=item.value("fine_verification_status",std::string{})=="VERIFIED";
      m.fine=item.value("fine_display_value",std::string{});
      m.fine_currency=item.value("fine_currency",std::string{});
      m.fine_from_utc=item.value("fine_effective_from_utc",std::string{});
      m.fine_to_utc=item.value("fine_effective_to_utc",std::string{});
      if(m.status=="VERIFIED"&&(m.event_type.empty()||m.version_id.empty()||m.provision_id.empty()||
         m.summary.empty()||!url_is_official(m.source_url)||m.act_name.empty()||m.act_number.empty()||
         m.article_number.empty()||!iso_utc(m.verified_at_utc)||!iso_utc(m.valid_from_utc)||
         (!m.valid_to_utc.empty()&&!iso_utc(m.valid_to_utc)))) {
        error="verified legal mapping lacks exact provision identity, official source, verification time, or effective interval";return false;
      }
      if(m.fine_verified){
        bool amount_valid=false;
        try{const double amount=std::stod(m.fine);amount_valid=std::isfinite(amount)&&amount>0;}catch(...){amount_valid=false;}
        if(!amount_valid||m.fine_currency.empty()||!iso_utc(m.fine_from_utc)||
           (!m.fine_to_utc.empty()&&!iso_utc(m.fine_to_utc))||m.status!="VERIFIED"){
          m.fine_verified=false;m.fine.clear();m.fine_currency.clear();
        }
      }else{m.fine.clear();m.fine_currency.clear();}
      loaded.push_back(std::move(m));
    }
    for(const auto& item:root.value("exceptions",json::array())){
      Exception e;e.code=item.value("exception_code",std::string{});e.status=item.value("verification_status",std::string("LEGAL_REFERENCE_UNVERIFIED"));
      e.version_id=item.value("legal_version_id",std::string{});e.provision_id=item.value("provision_id",std::string{});
      e.summary=item.value("verified_summary",std::string{});e.source_url=item.value("official_source_url",std::string{});
      e.verified_at_utc=item.value("verified_at_utc",std::string{});e.valid_from_utc=item.value("valid_from_utc",std::string{});e.valid_to_utc=item.value("valid_to_utc",std::string{});
      if(item.contains("technical_event_types"))e.event_types=item.at("technical_event_types").get<std::vector<std::string>>();
      if(e.status=="VERIFIED"&&(e.code.empty()||e.event_types.empty()||e.version_id.empty()||e.provision_id.empty()||e.summary.empty()||
         !url_is_official(e.source_url)||!iso_utc(e.verified_at_utc)||!iso_utc(e.valid_from_utc)||(!e.valid_to_utc.empty()&&!iso_utc(e.valid_to_utc)))){
        error="verified legal exception lacks provision identity, official source, verification time, or effective interval";return false;
      }
      loaded_exceptions.push_back(std::move(e));
    }
    mappings_=std::move(loaded);exceptions_=std::move(loaded_exceptions); error.clear(); return true;
  } catch(const std::exception& ex) {error=std::string("invalid legal rules JSON: ")+ex.what();return false;}
}

LegalAssessment LegalEngine::assess(const ViolationCandidate& candidate,
    const std::string& zone_type,UtcTime event_time,const LegalContext& context) const {
  const std::string event=candidate.type==ViolationType::PotentialNoParking?"NO_PARKING":"BUS_LANE";
  const std::string when=utc_iso(event_time);
  for(const auto& code:context.observed_exception_codes){
    for(const auto& exception:exceptions_)if(exception.code==code&&
       std::find(exception.event_types.begin(),exception.event_types.end(),event)!=exception.event_types.end()&&
       exception.status=="VERIFIED"&&when>=exception.valid_from_utc&&(exception.valid_to_utc.empty()||when<=exception.valid_to_utc)){
      LegalAssessment result;result.status="POTENTIAL_EXCEPTION_REQUIRES_HUMAN_REVIEW";result.legal_version_id=exception.version_id;
      result.provision_id=exception.provision_id;result.summary=exception.summary;result.official_source_url=exception.source_url;
      result.verified_at_utc=exception.verified_at_utc;return result;
    }
  }
  if(!context.observed_exception_codes.empty()){
    LegalAssessment result;result.summary="A potentially applicable exception was reported but not verified for this event/time.";return result;
  }
  for(const auto& mapping:mappings_) if(mapping.event_type==event&&mapping.zone_type==zone_type&&mapping.status=="VERIFIED"&&
      when>=mapping.valid_from_utc&&(mapping.valid_to_utc.empty()||when<=mapping.valid_to_utc)&&
      (candidate.legal_reference_id.empty()||candidate.legal_reference_id==mapping.provision_id)) {
    LegalAssessment result; result.status="POTENTIAL_BASIS_VERIFIED";
    result.legal_version_id=mapping.version_id; result.provision_id=mapping.provision_id;
    result.summary=mapping.summary;result.official_source_url=mapping.source_url;result.legal_act_name=mapping.act_name;
    result.legal_act_number=mapping.act_number;result.article_number=mapping.article_number;result.verified_at_utc=mapping.verified_at_utc;
    result.fine_displayable=mapping.fine_verified&&!mapping.fine.empty()&&when>=mapping.fine_from_utc&&
      (mapping.fine_to_utc.empty()||when<=mapping.fine_to_utc);
    result.fine_amount=result.fine_displayable?mapping.fine:std::string{};
    result.fine_currency=result.fine_displayable?mapping.fine_currency:std::string{};return result;
  }
  LegalAssessment result; result.summary="No verified applicable legal mapping is configured.";
  return result;
}

}  // namespace prishtina
