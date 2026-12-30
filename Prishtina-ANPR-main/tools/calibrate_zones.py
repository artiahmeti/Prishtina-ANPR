#!/usr/bin/env python3
"""Click polygon zones from a still image or first video frame.

Keys: left click adds a vertex; u undoes; r resets; s validates and saves;
q exits without saving. Vertices are stored normalized to the source frame.
"""
from __future__ import annotations
import argparse
import json
import os
import tempfile
from pathlib import Path


def valid_polygon(points):
    if len(points) < 3 or len(set(points)) != len(points): return False
    area = sum(points[i][0]*points[(i+1)%len(points)][1]-points[(i+1)%len(points)][0]*points[i][1] for i in range(len(points)))
    if abs(area) < 1e-8: return False
    def orient(a,b,c): return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
    def on(a,b,c): return min(a[0],c[0])-1e-9 <= b[0] <= max(a[0],c[0])+1e-9 and min(a[1],c[1])-1e-9 <= b[1] <= max(a[1],c[1])+1e-9
    def intersects(a,b,c,d):
        o1,o2,o3,o4=orient(a,b,c),orient(a,b,d),orient(c,d,a),orient(c,d,b)
        if ((o1>0>o2 or o2>0>o1) and (o3>0>o4 or o4>0>o3)): return True
        return (abs(o1)<1e-9 and on(a,c,b)) or (abs(o2)<1e-9 and on(a,d,b)) or (abs(o3)<1e-9 and on(c,a,d)) or (abs(o4)<1e-9 and on(c,b,d))
    n=len(points)
    for i in range(n):
        for j in range(i+1,n):
            if j==i or (i+1)%n==j or (j+1)%n==i: continue
            if intersects(points[i],points[(i+1)%n],points[j],points[(j+1)%n]): return False
    return True


def load_frame(path):
    import cv2
    image=cv2.imread(str(path))
    if image is not None: return image
    cap=cv2.VideoCapture(str(path))
    try:
        ok,frame=cap.read()
        if not ok or frame is None: raise ValueError(f"cannot decode image or video frame: {path}")
        return frame
    finally: cap.release()


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("frame",type=Path,help="image, MP4, or AVI to calibrate against")
    parser.add_argument("--camera-id",required=True)
    parser.add_argument("--zone-id",required=True)
    parser.add_argument("--type",required=True,choices=("NO_PARKING","BUS_LANE","WHITELIST"))
    parser.add_argument("--config",type=Path,default=Path("config/zones.json"))
    parser.add_argument("--dwell-seconds",type=float,default=30)
    parser.add_argument("--min-violation-frames",type=int,default=5)
    parser.add_argument("--min-occupancy-seconds",type=float,default=1)
    args=parser.parse_args()
    if not args.zone_id.strip() or not args.camera_id.strip(): parser.error("camera and zone IDs must not be empty")
    if args.dwell_seconds<=0 or args.min_violation_frames<1 or args.min_occupancy_seconds<0: parser.error("thresholds are invalid")
    try: import cv2
    except ImportError: parser.error("OpenCV Python bindings are required (python -m pip install opencv-python)")
    import numpy as np
    try: frame=load_frame(args.frame)
    except ValueError as exc: parser.error(str(exc))
    h,w=frame.shape[:2]
    if w<1 or h<1: parser.error("frame dimensions are invalid")
    points=[]
    color=(64,210,255) if args.type=="NO_PARKING" else (100,230,150)
    window="Zone calibration — click vertices · U undo · R reset · S save · Q quit"
    def click(event,x,y,flags,param):
        if event==cv2.EVENT_LBUTTONDOWN: points.append((int(x),int(y)))
    cv2.namedWindow(window,cv2.WINDOW_NORMAL);cv2.setMouseCallback(window,click)
    saved=False
    while True:
        view=frame.copy()
        for i,p in enumerate(points):
            cv2.circle(view,p,5,(20,20,240),-1);cv2.putText(view,str(i+1),(p[0]+7,p[1]-7),cv2.FONT_HERSHEY_SIMPLEX,.55,(255,255,255),1,cv2.LINE_AA)
        if len(points)>=2: cv2.polylines(view,[np.array(points,dtype='int32')],False,color,2,cv2.LINE_AA)
        if len(points)>=3: cv2.polylines(view,[np.array(points,dtype='int32')],True,color,1,cv2.LINE_AA)
        cv2.putText(view,f"{args.camera_id} · {args.zone_id} · {args.type}",(14,28),cv2.FONT_HERSHEY_SIMPLEX,.65,(255,255,255),2,cv2.LINE_AA)
        cv2.imshow(window,view); key=cv2.waitKey(30)&0xff
        if key in (ord('q'),27): break
        if key==ord('u') and points: points.pop()
        if key==ord('r'): points.clear()
        if key==ord('s'):
            if not valid_polygon(points): print("Cannot save: polygon needs 3+ distinct vertices, nonzero area, and no self-intersections.");continue
            try:
                document=json.loads(args.config.read_text()) if args.config.exists() else {"schema_version":1,"coordinate_convention":"normalized_image_xy_0_to_1","zones":[]}
                if document.get("schema_version")!=1 or document.get("coordinate_convention")!="normalized_image_xy_0_to_1" or not isinstance(document.get("zones"),list): raise ValueError("zone configuration has an unsupported shape")
                vertices=[[round(x/w,8),round(y/h,8)] for x,y in points]
                zone={"zone_id":args.zone_id,"camera_id":args.camera_id,"type":args.type,"enabled":True,"vertices":vertices,"calibration_width":w,"calibration_height":h,"max_observation_gap_seconds":5}
                if args.type=="NO_PARKING": zone.update(dwell_seconds=args.dwell_seconds,stationary_pixel_threshold=8.0,min_track_confidence=.6,min_observation_duration_seconds=10,cooldown_seconds=120)
                if args.type=="BUS_LANE": zone.update(occupancy_criterion="representative_point_inside",min_violation_frames=args.min_violation_frames,min_occupancy_seconds=args.min_occupancy_seconds)
                document["zones"]=[z for z in document["zones"] if z.get("zone_id")!=args.zone_id]+[zone]
                args.config.parent.mkdir(parents=True,exist_ok=True)
                fd,name=tempfile.mkstemp(prefix=args.config.name+".",suffix=".tmp",dir=args.config.parent)
                with os.fdopen(fd,"w",encoding="utf-8") as out:
                    json.dump(document,out,indent=2);out.write("\n");out.flush();os.fsync(out.fileno())
                os.replace(name,args.config);saved=True;print(f"Saved zone {args.zone_id} to {args.config}");break
            except (OSError,ValueError,json.JSONDecodeError) as exc:
                if "name" in locals() and os.path.exists(name): os.unlink(name)
                print(f"Save failed: {exc}")
    cv2.destroyAllWindows()
    return 0 if saved else 1


if __name__=="__main__": raise SystemExit(main())
