#include "prishtina/ingest/video_source.hpp"
#include "prishtina/anpr/plate_recognizer.hpp"
#include "prishtina/evidence/evidence_package.hpp"
#include "prishtina/legal/legal_engine.hpp"
#include "prishtina/rules/violation_engine.hpp"
#include "prishtina/vision/detector.hpp"
#include "prishtina/vision/tracker.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace prishtina;
namespace {
int checks=0;
void expect(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
UtcTime at(int seconds){return UtcTime{}+std::chrono::seconds(seconds);}
Zone square(ZoneType type=ZoneType::NoParking){
  Zone z; z.zone_id="Z1";z.camera_id="C1";z.type=type;
  z.polygon=PolygonGeometry({{0,0},{1,0},{1,1},{0,1}});
  z.dwell_seconds=30;z.stationary_pixel_threshold=8;z.min_track_confidence=.5;
  z.min_observation_duration_seconds=5;z.cooldown_seconds=120;z.min_violation_frames=5;z.min_occupancy_seconds=1;
  return z;
}
TrackedVehicle vehicle(int x,int time,int id=1,VehicleClass cls=VehicleClass::Car){
  TrackedVehicle v;v.track_id=id;v.box={static_cast<double>(x),10,20,20};v.vehicle_class=cls;
  v.confidence=.9;v.first_seen_utc=at(0);v.last_seen_utc=at(time);v.currently_observed=true;
  v.image_width=100;v.image_height=100;return v;
}
}
int main(){
  try {
    // 1. Polygon containment and validation.
    PolygonGeometry polygon({{0,0},{1,0},{1,1},{0,1}});
    expect(polygon.valid()&&polygon.contains({.5,.5})&&!polygon.contains({1.1,.5}),"polygon containment");
    expect(!PolygonGeometry({{0,0},{1,1},{0,1},{1,0}}).valid(),"self-intersecting polygon is rejected");
    // 2. Representative point and IOU.
    expect(representative_point({10,20,20,10}).y==28,"representative point uses lower center");
    expect(intersection_over_union({0,0,10,10},{5,0,10,10})>0.3,"IOU overlap");
    YoloV8Decoder decoder({VehicleClass::Car,VehicleClass::Truck},.5,.4,100,100);
    RawTensor raw{{1,6,3},{20,21,70,20,20,70,20,20,10,20,20,10,.9,.8,.7,.1,.1,.2}};
    auto decoded=decoder.decode({raw},100,100);
    expect(decoded.size()==2,"YOLO decoder applies confidence filtering and class-aware NMS");
    // 3. Persistent tracking across small motion and a missing frame.
    IouTracker tracker({.2,2,16});
    auto t0=tracker.update({Detection{{10,10,20,20},VehicleClass::Car,.9,{}}},at(0),100,100);
    auto id=t0.front().track_id;
    auto t1=tracker.update({Detection{{11,10,20,20},VehicleClass::Car,.9,{}}},at(1),100,100);
    expect(t1.front().track_id==id,"tracker retains id for associated vehicle");
    auto lost=tracker.update({},at(2),100,100);
    expect(lost.size()==1&&!lost.front().currently_observed,"tracker retains short occlusion");
    // 4. Bounded queue stays bounded and counts dropped frames.
    FrameQueue queue(2); Frame a;a.frame_id=1;Frame b;b.frame_id=2;Frame c;c.frame_id=3;
    queue.push(a);queue.push(b);queue.push(c);
    expect(queue.size()==2&&queue.dropped_frames()==1&&queue.pop()->frame_id==2,"bounded queue drop-oldest policy");
    queue.close();
    // 5. Technical dwell below threshold does not emit.
    NoParkingRule below;auto no_zone=square();
    expect(below.evaluate(no_zone,vehicle(10,0),"C1").empty(),"no parking starts dwell clock");
    for(int t=1;t<30;++t) below.evaluate(no_zone,vehicle(10,t),"C1");
    expect(below.evaluate(no_zone,vehicle(10,29),"C1").empty(),"below dwell threshold is not emitted");
    // 6. Dwell beyond threshold emits a technical candidate, not a legal finding.
    auto event=below.evaluate(no_zone,vehicle(10,31),"C1");
    expect(event.size()==1&&event[0].legal_assessment_status=="LEGAL_REFERENCE_UNVERIFIED","dwell emits candidate with unverified legal status");
    // 7. Duplicate prevention for a continuous stop.
    expect(below.evaluate(no_zone,vehicle(10,35),"C1").empty(),"continuous stop emits once");
    // 8. Movement resets stationary timer.
    NoParkingRule moving;
    moving.evaluate(no_zone,vehicle(10,0),"C1");
    for(int t=1;t<=20;++t) moving.evaluate(no_zone,vehicle(10,t),"C1");
    expect(moving.evaluate(no_zone,vehicle(30,21),"C1").empty(),"movement resets dwell timer");
    for(int t=22;t<=50;++t) moving.evaluate(no_zone,vehicle(30,t),"C1");
    expect(moving.evaluate(no_zone,vehicle(30,50),"C1").empty(),"post-movement dwell remains below threshold");
    expect(moving.evaluate(no_zone,vehicle(30,52),"C1").size()==1,"post-movement dwell eventually qualifies");
    // 9. Leaving and re-entering resets the zone occupancy clock.
    NoParkingRule reentry;
    reentry.evaluate(no_zone,vehicle(10,0),"C1");
    for(int t=1;t<=31;++t) reentry.evaluate(no_zone,vehicle(10,t),"C1");
    auto outside=vehicle(110,32); expect(reentry.evaluate(no_zone,outside,"C1").empty(),"leaving zone clears active dwell state");
    expect(reentry.evaluate(no_zone,vehicle(10,33),"C1").empty(),"re-entry starts a new dwell interval");
    // 10. Bus lane needs persistent qualifying occupancy; a short intersection is not enough.
    BusLaneRule bus_rule; auto bus_zone=square(ZoneType::BusLane);
    for(int i=0;i<4;++i) expect(bus_rule.evaluate(bus_zone,vehicle(10,i,2),"C1").empty(),"bus lane pre-threshold occupancy");
    expect(bus_rule.evaluate(bus_zone,vehicle(10,4,2),"C1").size()==1,"persistent bus lane occupancy emits candidate");
    // 11. Whitelist normalization, validity, zone and vehicle-class matching.
    WhitelistManager whitelist;whitelist.add("01-123-ab","Z1",VehicleClass::Bus,at(0),at(10));
    expect(whitelist.authorized(" 01-123-AB ","Z1",VehicleClass::Bus,at(5)),"normalized valid whitelist match");
    expect(!whitelist.authorized("01-123-AB","Z2",VehicleClass::Bus,at(5)),"whitelist is zone-specific");
    // 12. Authorized bus entry is suppressed only by explicit configured authorization.
    ZoneManager zones;std::string error;
    const std::string zone_json=R"({"schema_version":1,"coordinate_convention":"normalized_image_xy_0_to_1","zones":[{"zone_id":"Z1","camera_id":"C1","type":"BUS_LANE","enabled":true,"vertices":[[0,0],[1,0],[1,1],[0,1]],"min_violation_frames":1,"min_occupancy_seconds":0}]})";
    expect(zones.load_json_text(zone_json,error),"load simulation zones");
    ViolationEngine engine(zones);engine.whitelist().add("BUS-1","Z1",VehicleClass::Bus,at(0),at(100));
    auto authorized=vehicle(10,1,9,VehicleClass::Bus);authorized.recognized_plate="bus-1";
    expect(engine.update("C1",{authorized},100,100).empty(),"authorized bus is exempt through configured whitelist");
    // 13. Short tracking loss does not erase accumulated bus occupancy.
    BusLaneRule loss_rule;loss_rule.evaluate(bus_zone,vehicle(10,0,4),"C1");
    loss_rule.evaluate(bus_zone,vehicle(10,1,4),"C1");auto missing=vehicle(10,2,4);missing.currently_observed=false;
    expect(loss_rule.evaluate(bus_zone,missing,"C1").empty(),"occlusion does not create an event");
    loss_rule.evaluate(bus_zone,vehicle(10,3,4),"C1");loss_rule.evaluate(bus_zone,vehicle(10,4,4),"C1");
    expect(loss_rule.evaluate(bus_zone,vehicle(10,5,4),"C1").size()==1,"occupancy resumes after short tracking loss");
    // 14. Long gaps reset rule duration and cannot imply continuous occupancy.
    NoParkingRule gap_parking;gap_parking.evaluate(no_zone,vehicle(10,0),"C1");
    expect(gap_parking.evaluate(no_zone,vehicle(10,30),"C1").empty(),"long parking observation gap resets dwell");
    BusLaneRule gap_bus;auto short_bus_zone=bus_zone;short_bus_zone.min_violation_frames=3;short_bus_zone.min_occupancy_seconds=0;
    gap_bus.evaluate(short_bus_zone,vehicle(10,0,5),"C1");gap_bus.evaluate(short_bus_zone,vehicle(10,1,5),"C1");
    expect(gap_bus.evaluate(short_bus_zone,vehicle(10,20,5),"C1").empty(),"long bus-lane observation gap resets occupancy");
    gap_bus.evaluate(short_bus_zone,vehicle(10,21,5),"C1");
    expect(gap_bus.evaluate(short_bus_zone,vehicle(10,22,5),"C1").size()==1,"fresh post-gap occupancy qualifies only after configured frames");
    // 15. Exemptions clear previously accumulated lane occupancy.
    ZoneManager exemption_zones;const std::string exemption_json=R"({"schema_version":1,"coordinate_convention":"normalized_image_xy_0_to_1","zones":[{"zone_id":"Z1","camera_id":"C1","type":"BUS_LANE","enabled":true,"vertices":[[0,0],[1,0],[1,1],[0,1]],"min_violation_frames":3,"min_occupancy_seconds":0}]})";
    expect(exemption_zones.load_json_text(exemption_json,error),"load whitelist reset test zone");
    ViolationEngine exemption_engine(exemption_zones);exemption_engine.whitelist().add("BUS-1","Z1",VehicleClass::Bus,at(1),at(1));
    auto unlisted=vehicle(10,0,10,VehicleClass::Car);exemption_engine.update("C1",{unlisted},100,100);
    auto exempted=vehicle(10,1,10,VehicleClass::Bus);exempted.recognized_plate="BUS-1";
    expect(exemption_engine.update("C1",{exempted},100,100).empty(),"whitelist match resets active occupancy");
    unlisted.last_seen_utc=at(2);exemption_engine.update("C1",{unlisted},100,100);
    unlisted.last_seen_utc=at(3);expect(exemption_engine.update("C1",{unlisted},100,100).empty(),"pre-exemption occupancy cannot trigger early event");
    unlisted.last_seen_utc=at(4);expect(exemption_engine.update("C1",{unlisted},100,100).size()==1,"fresh post-exemption occupancy eventually qualifies");
    // 16. An empty/unverified legal ruleset fails closed and exposes no fine.
    LegalEngine legal;expect(legal.load_rules_file("config/legal_rules.json",error),"load legal ruleset");
    ViolationCandidate candidate;candidate.type=ViolationType::PotentialBusLane;
    auto assessment=legal.assess(candidate,"BUS_LANE",at(1));
    expect(assessment.status=="LEGAL_REFERENCE_UNVERIFIED"&&!assessment.fine_displayable,"unverified rule has no legal recommendation or fine");
    // 17. Plate normalization and weighted multi-frame recognition.
    PlateRecognizer plates({{"kosovo","^[0-9]{2}-[0-9]{3}-[A-Z]{2}$"}},3,2,.5);
    expect(PlateRecognizer::normalize(" 01-123-ab ")=="01-123-AB","plate normalization preserves structure and uppercases");
    const std::vector<PlateObservation> reads{{"01-123-ab",.9,.8,at(1),1},{"01-123-AB",.8,.9,at(2),2},{"01-128-AB",.99,.9,at(3),3}};
    const auto plate=plates.vote(reads);
    expect(plate.status=="RECOGNIZED"&&plate.text=="01-123-AB"&&plate.supporting_observations==2,"multi-frame plate vote resolves consistent observations");
    expect(plates.vote({reads[0]}).text=="UNREADABLE","single observation below support threshold stays unreadable");
    PlateObservationStore plate_store(2);
    plate_store.remember(7,reads[0]);plate_store.remember(7,reads[1]);plate_store.remember(7,reads[2]);
    expect(plate_store.observations(7).size()==2,"plate observation store bounds per-track history");
    expect(plate_store.recognize(7,plates).status=="UNREADABLE","a conflicting high-quality read cannot pass minimum support");
    PlateObservationStore reliable_store(3);reliable_store.remember(7,reads[0]);reliable_store.remember(7,reads[1]);
    expect(reliable_store.recognize(7,plates).status=="RECOGNIZED","per-track stored plate observations feed voting");
    // 18. Evidence package writes immutable artifacts and detects tampering.
    const auto evidence_root=(std::filesystem::temp_directory_path()/"prishtina_anpr_simulation").string();
    std::filesystem::remove_all(evidence_root);
    EvidencePackage package;std::vector<EvidenceFileRecord> records;
    expect(package.create(evidence_root,"event-1",{{"raw_scene.jpg",{1,2,3}},{"scene_wide.jpg",{4,5,6}},{"vehicle_crop.jpg",{7,8}},{"plate_crop.jpg",{9,10}}},"{}",error,&records),"evidence package writes artifacts and manifest");
    expect(records.size()==6&&package.verify(evidence_root,"event-1",error),"evidence hashes verify before modification");
    { std::ofstream tamper(std::filesystem::path(evidence_root)/"event-1"/"raw_scene.jpg",std::ios::binary|std::ios::trunc);tamper<<"bad"; }
    expect(!package.verify(evidence_root,"event-1",error),"evidence verification rejects modified artifact");
    std::filesystem::remove_all(evidence_root);
    std::cout<<"Simulation checks passed: "<<checks<<"\n";
    return EXIT_SUCCESS;
  } catch(const std::exception& ex) { std::cerr<<"Simulation failure: "<<ex.what()<<"\n";return EXIT_FAILURE; }
}
