#include "prishtina/rules/zone_manager.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>

namespace prishtina {
using json = nlohmann::json;

namespace {
bool segments_intersect(Point2d a, Point2d b, Point2d c, Point2d d) {
  auto orient=[](Point2d p,Point2d q,Point2d r){return (q.x-p.x)*(r.y-p.y)-(q.y-p.y)*(r.x-p.x);};
  const double o1=orient(a,b,c),o2=orient(a,b,d),o3=orient(c,d,a),o4=orient(c,d,b);
  auto on=[](Point2d p,Point2d q,Point2d r){return q.x>=std::min(p.x,r.x)-1e-10&&q.x<=std::max(p.x,r.x)+1e-10&&q.y>=std::min(p.y,r.y)-1e-10&&q.y<=std::max(p.y,r.y)+1e-10;};
  if(((o1>0&&o2<0)||(o1<0&&o2>0)) && ((o3>0&&o4<0)||(o3<0&&o4>0))) return true;
  return (std::abs(o1)<1e-10&&on(a,c,b))||(std::abs(o2)<1e-10&&on(a,d,b))||
         (std::abs(o3)<1e-10&&on(c,a,d))||(std::abs(o4)<1e-10&&on(c,b,d));
}
VehicleClass parse_class(const std::string& value) {
  if(value=="Car") return VehicleClass::Car; if(value=="Truck") return VehicleClass::Truck;
  if(value=="Bus") return VehicleClass::Bus; if(value=="Motorcycle") return VehicleClass::Motorcycle;
  return VehicleClass::Unknown;
}
}

PolygonGeometry::PolygonGeometry(std::vector<Point2d> vertices) : vertices_(std::move(vertices)) {}
bool PolygonGeometry::valid(std::string* reason) const {
  auto fail=[&](const char* message){if(reason)*reason=message;return false;};
  if(vertices_.size()<3) return fail("polygon requires at least three vertices");
  double twice_area=0;
  std::set<std::pair<double,double>> unique_vertices;
  for(std::size_t i=0;i<vertices_.size();++i){
    const auto a=vertices_[i],b=vertices_[(i+1)%vertices_.size()];
    if(!std::isfinite(a.x)||!std::isfinite(a.y)) return fail("polygon contains non-finite coordinate");
    if(!unique_vertices.emplace(a.x,a.y).second) return fail("polygon contains duplicate vertices");
    twice_area+=a.x*b.y-b.x*a.y;
    for(std::size_t j=i+1;j<vertices_.size();++j){
      const std::size_t in=(i+1)%vertices_.size(),jn=(j+1)%vertices_.size();
      if(i==j||in==j||jn==i) continue;
      if(segments_intersect(a,b,vertices_[j],vertices_[jn])) return fail("polygon self-intersects");
    }
  }
  if(std::abs(twice_area)<1e-9) return fail("polygon area is zero");
  return true;
}
bool PolygonGeometry::contains(Point2d p) const {
  if(vertices_.size()<3) return false;
  bool inside=false;
  for(std::size_t i=0,j=vertices_.size()-1;i<vertices_.size();j=i++) {
    const auto a=vertices_[i],b=vertices_[j];
    const double cross=(p.x-a.x)*(b.y-a.y)-(p.y-a.y)*(b.x-a.x);
    const double dot=(p.x-a.x)*(p.x-b.x)+(p.y-a.y)*(p.y-b.y);
    if(std::abs(cross)<1e-10&&dot<=1e-10) return true;
    const bool crosses=((a.y>p.y)!=(b.y>p.y)) &&
        (p.x<(b.x-a.x)*(p.y-a.y)/(b.y-a.y)+a.x);
    if(crosses) inside=!inside;
  }
  return inside;
}

bool ZoneManager::load_json_file(const std::string& path,std::string& error) {
  std::ifstream file(path); if(!file){error="cannot open zone configuration: "+path;return false;}
  std::ostringstream content; content<<file.rdbuf(); return load_json_text(content.str(),error);
}
bool ZoneManager::load_json_text(const std::string& text,std::string& error) {
  try {
    const auto root=json::parse(text);
    if(root.at("schema_version").get<int>()!=1) {error="unsupported zone schema_version";return false;}
    if(root.at("coordinate_convention").get<std::string>()!="normalized_image_xy_0_to_1") {error="unsupported coordinate convention";return false;}
    std::vector<Zone> loaded; std::set<std::string> ids;
    for(const auto& item:root.at("zones")) {
      Zone zone; zone.zone_id=item.at("zone_id").get<std::string>(); zone.camera_id=item.at("camera_id").get<std::string>();
      const auto type=item.at("type").get<std::string>();
      if(type=="NO_PARKING") zone.type=ZoneType::NoParking; else if(type=="BUS_LANE") zone.type=ZoneType::BusLane;
      else if(type=="WHITELIST") zone.type=ZoneType::Whitelist; else {error="unknown zone type: "+type;return false;}
      if(zone.zone_id.empty()||zone.camera_id.empty()||!ids.insert(zone.zone_id).second){error="empty or duplicate zone/camera identifier";return false;}
      std::vector<Point2d> vertices;
      for(const auto& point:item.at("vertices")) {
        if(!point.is_array()||point.size()!=2){error="zone vertex must contain x,y";return false;}
        const double x=point[0].get<double>(),y=point[1].get<double>();
        if(x<0||x>1||y<0||y>1){error="normalized zone coordinate outside [0,1]";return false;}
        vertices.push_back({x,y});
      }
      zone.polygon=PolygonGeometry(std::move(vertices)); std::string why;
      if(!zone.polygon.valid(&why)){error="zone "+zone.zone_id+": "+why;return false;}
      zone.enabled=item.value("enabled",true);
      zone.calibration_width=item.value("calibration_width",0);
      zone.calibration_height=item.value("calibration_height",0);
      zone.dwell_seconds=item.value("dwell_seconds",30.0);
      zone.stationary_pixel_threshold=item.value("stationary_pixel_threshold",8.0);
      zone.min_track_confidence=item.value("min_track_confidence",0.60);
      zone.min_observation_duration_seconds=item.value("min_observation_duration_seconds",10.0);
      zone.cooldown_seconds=item.value("cooldown_seconds",120.0);
      zone.min_violation_frames=item.value("min_violation_frames",std::size_t{5});
      zone.min_occupancy_seconds=item.value("min_occupancy_seconds",1.0);
      zone.max_observation_gap_seconds=item.value("max_observation_gap_seconds",5.0);
      if(!std::isfinite(zone.dwell_seconds)||!std::isfinite(zone.stationary_pixel_threshold)||
         !std::isfinite(zone.min_track_confidence)||!std::isfinite(zone.min_observation_duration_seconds)||
         !std::isfinite(zone.cooldown_seconds)||!std::isfinite(zone.min_occupancy_seconds)||
         !std::isfinite(zone.max_observation_gap_seconds)||zone.dwell_seconds<=0||
         zone.stationary_pixel_threshold<=0||zone.min_track_confidence<0||zone.min_track_confidence>1||
         zone.min_observation_duration_seconds<0||zone.cooldown_seconds<0||zone.min_occupancy_seconds<0||
         zone.max_observation_gap_seconds<=0||zone.min_violation_frames==0){error="invalid threshold in zone "+zone.zone_id;return false;}
      if((zone.calibration_width==0)!=(zone.calibration_height==0)||zone.calibration_width<0||zone.calibration_height<0){error="calibration dimensions must be both positive or both omitted in zone "+zone.zone_id;return false;}
      loaded.push_back(std::move(zone));
    }
    zones_=std::move(loaded); by_id_.clear();
    for(std::size_t i=0;i<zones_.size();++i) by_id_[zones_[i].zone_id]=i;
    error.clear(); return true;
  } catch(const std::exception& ex) {error=std::string("invalid zone JSON: ")+ex.what();return false;}
}
std::vector<Zone> ZoneManager::zones_for_camera(const std::string& camera_id) const {
  std::vector<Zone> result;
  for(const auto& zone:zones_) if(zone.camera_id==camera_id&&zone.enabled) result.push_back(zone);
  return result;
}
const Zone* ZoneManager::find(const std::string& zone_id) const {
  const auto it=by_id_.find(zone_id); return it==by_id_.end()?nullptr:&zones_[it->second];
}

std::string WhitelistManager::normalize_plate(std::string value) {
  std::string result; result.reserve(value.size());
  for(unsigned char c:value) if(!std::isspace(c)) result.push_back(static_cast<char>(std::toupper(c)));
  return result;
}
void WhitelistManager::add(std::string plate,std::string zone,VehicleClass cls,UtcTime from,UtcTime to) {
  if(to<from) return; entries_.push_back({normalize_plate(std::move(plate)),std::move(zone),cls,from,to});
}
bool WhitelistManager::authorized(std::string plate,const std::string& zone,VehicleClass cls,UtcTime at) const {
  plate=normalize_plate(std::move(plate));
  return std::any_of(entries_.begin(),entries_.end(),[&](const Entry& e){return e.plate==plate&&e.zone==zone&&
    (e.vehicle_class==VehicleClass::Unknown||e.vehicle_class==cls)&&at>=e.from&&at<=e.to;});
}

}  // namespace prishtina
