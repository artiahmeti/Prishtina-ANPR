#include "prishtina/rules/violation_engine.hpp"

#include <cmath>
#include <iomanip>
#include <iterator>
#include <openssl/rand.h>
#include <sstream>
#include <stdexcept>

namespace prishtina {
namespace {
std::string key_for(const Zone& z,std::uint64_t id){return z.zone_id+":"+std::to_string(id);}
std::string new_event_id(){
  unsigned char b[16];
  if(RAND_bytes(b,sizeof(b))!=1) throw std::runtime_error("cryptographic event id generation failed");
  b[6]=(b[6]&0x0f)|0x40; b[8]=(b[8]&0x3f)|0x80;
  std::ostringstream out;out<<std::hex<<std::setfill('0');
  for(int i=0;i<16;++i){if(i==4||i==6||i==8||i==10)out<<'-';out<<std::setw(2)<<static_cast<unsigned>(b[i]);}
  return out.str();
}
Point2d normalized_point(const TrackedVehicle& t){
  const auto p=representative_point(t.box);
  return {t.image_width>0?p.x/t.image_width:p.x,t.image_height>0?p.y/t.image_height:p.y};
}
double seconds(UtcTime a,UtcTime b){return std::chrono::duration<double>(a-b).count();}
}

std::vector<ViolationCandidate> NoParkingRule::evaluate(const Zone& zone,
    const TrackedVehicle& track,const std::string& camera_id) {
  std::vector<ViolationCandidate> result;
  const auto key=key_for(zone,track.track_id);
  const auto point=normalized_point(track);
  if(!track.currently_observed) return result;
  if(!zone.polygon.contains(point)||track.confidence<zone.min_track_confidence) {
    states_.erase(key); return result;
  }
  auto [it,inserted]=states_.try_emplace(key,State{track.last_seen_utc,representative_point(track.box),track.last_seen_utc,false});
  auto& state=it->second;
  if(!inserted&&seconds(track.last_seen_utc,state.last_observation)>zone.max_observation_gap_seconds){
    state.stationary_since=track.last_seen_utc;state.baseline=representative_point(track.box);state.emitted=false;
  }
  state.last_observation=track.last_seen_utc;
  const Point2d current=representative_point(track.box);
  const double displacement=std::hypot(current.x-state.baseline.x,current.y-state.baseline.y);
  if(displacement>zone.stationary_pixel_threshold) {
    state.stationary_since=track.last_seen_utc; state.baseline=current; state.emitted=false;
  }
  const double dwell=seconds(track.last_seen_utc,state.stationary_since);
  const double observed=seconds(track.last_seen_utc,state.stationary_since);
  if(!state.emitted&&dwell>=zone.dwell_seconds&&observed>=zone.min_observation_duration_seconds) {
    const auto previous=last_emitted_.find(key);
    const bool cooldown_elapsed=previous==last_emitted_.end()||
      seconds(track.last_seen_utc,previous->second)>=zone.cooldown_seconds;
    if(!cooldown_elapsed) return result;
    state.emitted=true; last_emitted_[key]=track.last_seen_utc;
    ViolationCandidate c; c.event_id=new_event_id(); c.camera_id=camera_id; c.zone_id=zone.zone_id;
    c.type=ViolationType::PotentialNoParking; c.track_id=track.track_id; c.occurred_at_utc=track.last_seen_utc;
    c.dwell_duration_seconds=dwell; c.technical_confidence=track.confidence;
    result.push_back(std::move(c));
  }
  return result;
}
void NoParkingRule::reset_track(std::uint64_t track_id) {
  const std::string suffix=":"+std::to_string(track_id);
  for(auto it=states_.begin();it!=states_.end();) if(it->first.ends_with(suffix)) it=states_.erase(it); else ++it;
}
void NoParkingRule::reset(const std::string& zone_id,std::uint64_t track_id){states_.erase(zone_id+":"+std::to_string(track_id));}

std::vector<ViolationCandidate> BusLaneRule::evaluate(const Zone& zone,
    const TrackedVehicle& track,const std::string& camera_id) {
  std::vector<ViolationCandidate> result; const auto key=key_for(zone,track.track_id);
  if(!track.currently_observed) return result;
  if(track.confidence<zone.min_track_confidence||!zone.polygon.contains(normalized_point(track))) {
    occupancy_.erase(key); return result;
  }
  auto [it,inserted]=occupancy_.try_emplace(key,Occupancy{0,track.last_seen_utc,track.last_seen_utc,false});
  if(!inserted&&seconds(track.last_seen_utc,it->second.last_observation)>zone.max_observation_gap_seconds){
    it->second=Occupancy{0,track.last_seen_utc,track.last_seen_utc,false};
  }
  auto& state=it->second; ++state.frames;
  state.last_observation=track.last_seen_utc;
  const double duration=seconds(track.last_seen_utc,state.first);
  if(!state.emitted&&state.frames>=zone.min_violation_frames&&duration>=zone.min_occupancy_seconds) {
    state.emitted=true;
    ViolationCandidate c; c.event_id=new_event_id(); c.camera_id=camera_id; c.zone_id=zone.zone_id;
    c.type=ViolationType::PotentialBusLane; c.track_id=track.track_id; c.occurred_at_utc=track.last_seen_utc;
    c.dwell_duration_seconds=duration; c.technical_confidence=track.confidence;
    result.push_back(std::move(c));
  }
  return result;
}
void BusLaneRule::reset(const std::string& zone_id,std::uint64_t track_id){occupancy_.erase(zone_id+":"+std::to_string(track_id));}

std::vector<ViolationCandidate> ViolationEngine::update(const std::string& camera_id,
    const std::vector<TrackedVehicle>& tracks,int,int) {
  std::vector<ViolationCandidate> result;
  for(const Zone& zone:zones_.zones_for_camera(camera_id)) {
    if(zone.type==ZoneType::Whitelist) continue;
    for(const auto& track:tracks) {
      if(!track.recognized_plate.empty()&&whitelist_.authorized(track.recognized_plate,zone.zone_id,
          track.vehicle_class,track.last_seen_utc)) { no_parking_.reset(zone.zone_id,track.track_id); bus_lane_.reset(zone.zone_id,track.track_id); continue; }
      auto candidates=zone.type==ZoneType::NoParking
          ? no_parking_.evaluate(zone,track,camera_id)
          : bus_lane_.evaluate(zone,track,camera_id);
      result.insert(result.end(),std::make_move_iterator(candidates.begin()),std::make_move_iterator(candidates.end()));
    }
  }
  return result;
}

}  // namespace prishtina
