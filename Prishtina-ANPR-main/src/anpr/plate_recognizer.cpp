#include "prishtina/anpr/plate_recognizer.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <regex>

namespace prishtina {

PlateRecognizer::PlateRecognizer(std::vector<PlateProfile> profiles,
                                 std::size_t top_n,
                                 std::size_t minimum_support,
                                 double minimum_confidence)
    : profiles_(std::move(profiles)), top_n_(std::max<std::size_t>(1, top_n)),
      minimum_support_(std::max<std::size_t>(1, minimum_support)),
      minimum_confidence_(std::clamp(minimum_confidence, 0.0, 1.0)) {}

std::string PlateRecognizer::normalize(const std::string& text) {
  std::string out;
  out.reserve(text.size());
  for (const unsigned char c : text) {
    if (std::isspace(c)) continue;
    out.push_back(static_cast<char>(std::toupper(c)));
  }
  return out;
}

bool PlateRecognizer::valid(const std::string& text) const {
  for (const auto& profile : profiles_) {
    try {
      if (!profile.pattern.empty() && std::regex_match(text, std::regex(profile.pattern))) return true;
    } catch (const std::regex_error&) {
      // Invalid operator configuration cannot make an observation valid.
    }
  }
  return false;
}

PlateRecognition PlateRecognizer::vote(const std::vector<PlateObservation>& observations) const {
  struct Tally { double weighted{}; double weight{}; std::size_t count{}; };
  std::map<std::string, Tally> tallies;
  std::size_t used = 0;
  for (const auto& observation : observations) {
    if (used++ >= top_n_) break;
    if(!std::isfinite(observation.ocr_confidence)||!std::isfinite(observation.sharpness))continue;
    const auto text = normalize(observation.text);
    const double confidence = std::clamp(observation.ocr_confidence, 0.0, 1.0);
    const double sharpness = std::clamp(observation.sharpness, 0.0, 1.0);
    if (text.empty() || !valid(text) || confidence < minimum_confidence_) continue;
    const double weight = confidence * (0.5 + 0.5 * sharpness);
    auto& tally = tallies[text];
    tally.weighted += weight;
    tally.weight += weight;
    ++tally.count;
  }
  PlateRecognition result;
  const Tally* best = nullptr;
  std::string best_text;
  bool tied = false;
  for (const auto& [text, tally] : tallies) {
    if (!best || tally.weighted > best->weighted) {
      best = &tally; best_text = text; tied = false;
    } else if (std::abs(tally.weighted - best->weighted) < 1e-9) {
      tied = true;
    }
  }
  if (!best || tied || best->count < minimum_support_) return result;
  result.text = best_text;
  result.confidence = best->weight / static_cast<double>(best->count);
  result.supporting_observations = best->count;
  result.status = "RECOGNIZED";
  return result;
}

PlateObservationStore::PlateObservationStore(std::size_t top_n):top_n_(std::max<std::size_t>(1,top_n)){}
bool PlateObservationStore::remember(std::uint64_t track_id,PlateObservation observation){
  if(!std::isfinite(observation.ocr_confidence)||!std::isfinite(observation.sharpness))return false;
  observation.ocr_confidence=std::clamp(observation.ocr_confidence,0.0,1.0);
  observation.sharpness=std::clamp(observation.sharpness,0.0,1.0);
  auto& values=by_track_[track_id];
  for(auto& current:values)if(current.frame_id==observation.frame_id){
    const double old_score=current.ocr_confidence*(0.5+0.5*current.sharpness);
    const double new_score=observation.ocr_confidence*(0.5+0.5*observation.sharpness);
    if(new_score>old_score)current=std::move(observation);
    return true;
  }
  values.push_back(std::move(observation));
  std::stable_sort(values.begin(),values.end(),[](const auto& a,const auto& b){
    const double left=a.ocr_confidence*(0.5+0.5*a.sharpness),right=b.ocr_confidence*(0.5+0.5*b.sharpness);
    return left>right;
  });
  if(values.size()>top_n_)values.resize(top_n_);
  return true;
}
std::vector<PlateObservation> PlateObservationStore::observations(std::uint64_t track_id)const{
  const auto it=by_track_.find(track_id);if(it==by_track_.end())return {};
  auto result=it->second;
  std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.timestamp_utc<b.timestamp_utc;});
  return result;
}
PlateRecognition PlateObservationStore::recognize(std::uint64_t track_id,const PlateRecognizer& recognizer)const{
  return recognizer.vote(observations(track_id));
}
void PlateObservationStore::forget(std::uint64_t track_id){by_track_.erase(track_id);}

}  // namespace prishtina
