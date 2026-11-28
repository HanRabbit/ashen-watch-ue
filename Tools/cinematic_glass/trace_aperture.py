#!/usr/bin/env python3
"""Area-weighted rays through the real west window triangles (not a lighting render).
Only static merged GLB layers are traced; no dynamic doors, instanced props or
shader evaluation. This tests whether the glazing has a line to daylight and where
an unobstructed directional ray could land. It cannot predict UE GI or exposure.
"""
from pathlib import Path
import sys,json
import numpy as np
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'Tools/cinematic_chapel_daylight'))
from inspect_chapel_windows import read_glb,accessor

def extract():
    parts=[]; labels=[]; panes=[]
    for layer in ('floors','landmarks','architecture','furniture'):
        g,b=read_glb(ROOT/f'SourceArt/three/{layer}.glb')
        assert len(g['nodes'])==1 and not {'matrix','translation','rotation','scale'}.intersection(g['nodes'][0])
        for p in g['meshes'][0]['primitives']:
            mat=g['materials'][p['material']]['name']
            xyz=accessor(g,b,p['attributes']['POSITION'])[:,(0,2,1)] # UE axes, in metres
            ts=xyz[accessor(g,b,p['indices']).reshape(-1,3)] if 'indices' in p else xyz.reshape(-1,3,3)
            if mat=='landmarks_2':
                mid=ts.mean(axis=1);panes.append(ts[(mid[:,0]>13.2)&(mid[:,0]<13.5)&(mid[:,1]>-18.6)&(mid[:,1]<-14.45)&(mid[:,2]>7.7)])
            if mat not in ('landmarks_1','landmarks_2'):
                parts.append(ts);labels.append(np.full(len(ts),mat))
    return np.concatenate(parts),np.concatenate(labels),np.concatenate(panes)

def intersect(tris, direction, origins):
    # With fixed ray directions, inverse determinants and cross products are shared.
    t0=tris[:,0];e=tris[:,1]-t0;f=tris[:,2]-t0;p=np.cross(direction,f);det=(e*p).sum(axis=1);v0=np.abs(det)>1e-7
    inv=np.divide(1.,det,out=np.zeros_like(det),where=v0);vpre=np.cross(e,direction);mt=np.cross(e,f)
    result=[]
    for org in origins:
        off=org-t0;u=(off*p).sum(axis=1)*inv;v=(off*vpre).sum(axis=1)*inv;t=(off*mt).sum(axis=1)*inv
        dist=np.where(v0 & (u>=0) & (v>=0)&(u+v<=1)&(t>.003),t,np.inf);i=dist.argmin();result.append((int(i),float(dist[i])))
    return result

def main():
    tris,labels,panes=extract();edges=panes[:,1:]-panes[:,None,0];areas=np.linalg.norm(np.cross(edges[:,0],edges[:,1]),axis=1)*.5
    rng=np.random.default_rng(492865);n=72;select=rng.choice(len(panes),size=n,p=areas/areas.sum());r=rng.uniform(size=(n,2));r[r.sum(axis=1)>1]=1-r[r.sum(axis=1)>1];samples=panes[select,0]+(edges[select]*r[:,:,None]).sum(axis=1)
    sky=json.loads((ROOT/'Tools/cinematic_chapel_daylight/windows.json').read_text())['sun_angles'];report={}
    for k in sky:
        sun=np.asarray(k['sun_direction_ue']);sun/=np.linalg.norm(sun)
        if sun[0]>=0: continue
        # Discard all triangles outside the entire sample bundle's 75m swept AABB first.
        def bundle(d):
            lo=np.minimum(samples.min(axis=0),samples.min(axis=0)+75*d);hi=np.maximum(samples.max(axis=0),samples.max(axis=0)+75*d)
            keep=((tris.max(axis=1)>=lo)&(tris.min(axis=1)<=hi)).all(axis=1)
            local_labels=labels[keep]

            return [(local_labels[j],t) if t<75 else (None,None) for j,t in intersect(tris[keep],d,samples)]
        outward=bundle(sun);inside=bundle(-sun); rec=[]
        for org,ext,hit in zip(samples,outward,inside):
            if ext[0] is None and hit[0] is not None:
                rec.append({'pane_m':org.round(3).tolist(),'receiver_m':(org-sun*hit[1]).round(3).tolist(),'receiver':str(hit[0])})
        report[k['key'] if 'key' in k else k['phase']]={'samples':n,'opening_area_m2':round(float(areas.sum()),2),'sun_ue_unit':sun.round(4).tolist(),'clear_to_sky_75m':sum(m is None for m,t in outward),'interior_hits':len(rec),'examples':rec[:10]}
    print(json.dumps(report,indent=2))
if __name__=='__main__':main()
