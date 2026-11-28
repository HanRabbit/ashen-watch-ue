"""Test the recorded eye-to-near-plane pyramid against independent, visible static LOD0
triangles at the two portals. Moving leaves are exercised separately in DoorwayLens.
Dependencies: numpy. Usage: check_lens.py index.csv Saved/SurfaceOwnership report.json
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path

import numpy as np


def clip_triangle(tri, planes):
    poly = list(tri)
    for normal, offset in planes:
        if not poly:
            return False
        new = []
        a = poly[-1]; da = a @ normal + offset
        for b in poly:
            db = b @ normal + offset
            if (da >= 0) != (db >= 0):
                new.append(a + (b - a) * (da / (da - db)))
            if db >= 0:
                new.append(b)
            a, da = b, db
        poly = new
    return bool(poly)


def inspect(index, faces):
    portals = {'gatehouse': ([-240,-90,0],[240,45,450]), 'chapel': ([1240,-1910,0],[1400,-1390,460])}
    batches, stats = {}, {}
    dtype = np.dtype([('id','<i4'), ('slot','<i4'), ('p','<f4',(3,3))])
    names = ('Architecture_OpaqueNanite','Landmarks_OpaqueNanite','Floors_OpaqueNanite')
    groups = [np.fromfile(faces / (n+'.faces'), dtype=dtype)['p'] for n in names]
    for name, (lo,hi) in portals.items():
        tris=np.concatenate([g[np.all((g.max(1)>=lo) & (g.min(1)<=hi), axis=1)] for g in groups]).astype(float)
        batches[name]=tris,tris.min(1),tris.max(1)
        stats[name]={'reference_triangles':len(tris), 'nearby_frames':0, 'hit_frames':[]}
    rows=list(csv.DictReader(index.open()))
    for row in rows:
        eye=np.array([float(row['eye_'+k+'_cm']) for k in 'xyz']); yaw,pitch,hfov=np.deg2rad([float(row[k]) for k in ('eye_yaw','eye_pitch','eye_fov')]); h=np.tan(hfov/2); v=h*9/16
        forward=np.array([np.cos(pitch)*np.cos(yaw),np.cos(pitch)*np.sin(yaw),np.sin(pitch)]); right=np.array([-np.sin(yaw),np.cos(yaw),0]); up=np.cross(forward,right)
        pts=np.array([eye]+[eye+10*(forward+x*h*right+y*v*up) for x in (-1,1) for y in (-1,1)]); lo,hi=pts.min(0),pts.max(0)
        planes=[(forward,0),(-forward,10),(h*forward+right,0),(h*forward-right,0),(v*forward+up,0),(v*forward-up,0)]
        for name,(pl,ph) in portals.items():
            if np.any(lo>ph) or np.any(hi<pl): continue
            stat=stats[name]; stat['nearby_frames']+=1; tris,tlo,thi=batches[name]; candidates=tris[np.all((thi>=lo) & (tlo<=hi),axis=1)]
            if any(clip_triangle(t-eye,planes) for t in candidates): stat['hit_frames'].append(int(row['frame']))
    return {'telemetry_sha256':hashlib.sha256(index.read_bytes()).hexdigest(), 'frames':len(rows), 'near_cm':10, 'aspect':'16:9', 'portals':stats}

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('index',type=Path);ap.add_argument('faces',type=Path);ap.add_argument('out',type=Path);a=ap.parse_args(); r=inspect(a.index,a.faces); a.out.write_text(json.dumps(r,indent=2)+'\n');print(r); assert all(s['nearby_frames'] and not s['hit_frames'] for s in r['portals'].values()), r
