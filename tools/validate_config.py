#!/usr/bin/env python3
"""Validate the example/runtime JSON configuration set without third-party packages."""
import argparse
import json
import math
import re
from pathlib import Path


def read_json(path):
    try: return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc: raise ValueError(f"{path}: {exc}") from exc


def require(condition, message):
    if not condition: raise ValueError(message)


def valid_polygon(points):
    if len(points)<3:return False
    for point in points:
        if not isinstance(point,list) or len(point)!=2 or any(not isinstance(v,(int,float)) or not math.isfinite(v) or v<0 or v>1 for v in point):return False
    if len({tuple(p) for p in points})!=len(points):return False
    area=sum(points[i][0]*points[(i+1)%len(points)][1]-points[(i+1)%len(points)][0]*points[i][1] for i in range(len(points)))
    if abs(area)<1e-9:return False
    def orient(a,b,c):return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
    def on(a,b,c):return min(a[0],c[0])-1e-9<=b[0]<=max(a[0],c[0])+1e-9 and min(a[1],c[1])-1e-9<=b[1]<=max(a[1],c[1])+1e-9
    def hit(a,b,c,d):
        o=(orient(a,b,c),orient(a,b,d),orient(c,d,a),orient(c,d,b))
        if ((o[0]>0>o[1] or o[1]>0>o[0]) and (o[2]>0>o[3] or o[3]>0>o[2])):return True
        return (abs(o[0])<1e-9 and on(a,c,b)) or (abs(o[1])<1e-9 and on(a,d,b)) or (abs(o[2])<1e-9 and on(c,a,d)) or (abs(o[3])<1e-9 and on(c,b,d))
    n=len(points)
    return not any(hit(points[i],points[(i+1)%n],points[j],points[(j+1)%n]) for i in range(n) for j in range(i+1,n) if (i+1)%n!=j and (j+1)%n!=i)


def validate(root: Path):
    docs={name:read_json(root/"config"/f"{name}.json") for name in ("app","cameras","zones","anpr","legal_rules")}
    app,cameras,zones,anpr,legal=(docs[k] for k in ("app","cameras","zones","anpr","legal_rules"))
    require(app.get("schema_version")==1 and app.get("environment") in {"development","simulation","staging","production"},"invalid app schema/environment")
    require(app.get("security",{}).get("require_authentication") is True,"operator authentication must remain enabled")
    camera_ids=set()
    for camera in cameras.get("cameras",[]):
        cid=camera.get("camera_id")
        require(isinstance(cid,str) and cid and cid not in camera_ids,f"empty or duplicate camera ID: {cid}")
        camera_ids.add(cid)
        require(camera.get("source_type") in {"rtsp","file","synthetic"},f"camera {cid} has unsupported source_type")
        require(isinstance(camera.get("target_fps"),(int,float)) and camera["target_fps"]>0,f"camera {cid} needs positive target_fps")
        require(isinstance(camera.get("frame_queue_capacity"),int) and camera["frame_queue_capacity"]>0,f"camera {cid} needs positive bounded queue capacity")
        require(isinstance(camera.get("uri_secret_ref"),str) and camera["uri_secret_ref"],f"camera {cid} must use a credential/source secret reference")
        require("uri" not in camera and "password" not in camera and "credentials" not in camera,f"camera {cid} must not store secret values in JSON")
    zone_ids=set()
    require(zones.get("coordinate_convention")=="normalized_image_xy_0_to_1","unsupported zone coordinate convention")
    for zone in zones.get("zones",[]):
        zid=zone.get("zone_id")
        require(isinstance(zid,str) and zid and zid not in zone_ids,f"empty or duplicate zone ID: {zid}")
        zone_ids.add(zid)
        require(zone.get("camera_id") in camera_ids,f"zone {zid} references unknown camera")
        require(zone.get("type") in {"NO_PARKING","BUS_LANE","WHITELIST"},f"zone {zid} has unknown type")
        require(valid_polygon(zone.get("vertices",[])),f"zone {zid} polygon is invalid")
        for key in ("calibration_width","calibration_height"):
            if key in zone:require(isinstance(zone[key],int) and zone[key]>0,f"zone {zid} has invalid {key}")
        require(("calibration_width" in zone)==("calibration_height" in zone),f"zone {zid} must store both calibration dimensions")
        for key in ("dwell_seconds","stationary_pixel_threshold","min_track_confidence","min_observation_duration_seconds","cooldown_seconds","min_violation_frames","min_occupancy_seconds","max_observation_gap_seconds"):
            if key in zone: require(isinstance(zone[key],(int,float)) and math.isfinite(zone[key]),f"zone {zid} has invalid {key}")
    require(anpr.get("schema_version")==1 and anpr.get("unreadable_value")=="UNREADABLE","invalid ANPR config contract")
    require(anpr.get("minimum_vote_support",1)<=anpr.get("top_n_observations_per_track",0),"minimum vote support exceeds retained observations")
    profile_ids=set()
    for profile in anpr.get("profiles",[]):
        require(profile.get("profile_id") not in profile_ids,f"duplicate plate profile: {profile.get('profile_id')}")
        profile_ids.add(profile.get("profile_id"))
        try:re.compile(profile["pattern"])
        except (KeyError,re.error) as exc:raise ValueError(f"invalid plate regex in {profile.get('profile_id')}") from exc
    require(legal.get("schema_version")==1 and legal.get("require_verified_provision") is True and legal.get("require_human_review") is True,"legal rules must fail closed and require review")
    for mapping in legal.get("mappings",[]):
        if mapping.get("verification_status")=="VERIFIED":
            for key in ("technical_event_type","zone_type","legal_version_id","provision_id","legal_act_name","legal_act_number","article_number","verified_summary","verified_at_utc","valid_from_utc","official_source_url"):
                require(bool(mapping.get(key)),f"verified legal mapping missing {key}")
            require(str(mapping["official_source_url"]).startswith("https://gzk.rks-gov.net/"),"verified legal source must use Kosovo Official Gazette")
    return len(camera_ids),len(zone_ids)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("--root",type=Path,default=Path(__file__).resolve().parents[1]);args=parser.parse_args()
    try:
        camera_count,zone_count=validate(args.root)
    except ValueError as exc:
        parser.error(str(exc))
    print(f"Configuration valid: {camera_count} cameras, {zone_count} zones; verified legal mappings are {len(read_json(args.root/'config/legal_rules.json').get('mappings', []))} configured.")
