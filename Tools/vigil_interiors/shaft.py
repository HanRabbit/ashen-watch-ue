"""Solar aperture audit. Centimetres in game, metres in the original static GLBs.
Rays from the real S1 opening must have both a clear path to the sky and >=1m
of travel in B1 to contribute a useful shaft. Not an irradiance measurement.
"""
import sys,json
from pathlib import Path
import numpy as np
T=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(T/'cinematic_glass'))
from trace_aperture import extract,intersect
tris,n,_=extract(); lo,hi=tris.min(1),tris.max(1)
def travel(d,o,reach):
    end=o+d*reach
    keep=((hi>=np.minimum(o,end).min(0))&(lo<=np.maximum(o,end).max(0))).all(1)
    return np.array([t for _,t in intersect(tris[keep],d,o)])
for key in json.loads((T/'cinematic_chapel_daylight/windows.json').read_text())['sun_angles']:
    if key['key'] not in {'morning','day'}:continue
    sun=np.asarray(key['sun_direction_ue']); sun/=np.linalg.norm(sun)
    o=np.array([(x,y,-.78) for x in np.arange(4.65,10.02,.19) for y in np.arange(-10.8,-8.98,.12)])
    o=o[travel(sun,o,40)>40]; t=travel(-sun,o,5); clear=(t>1)&(t<5)
    print(key['key'], 'origins / receivers (median metres UE XYZ)', np.median(o[clear],axis=0), np.median(o[clear]-t[clear,None]*sun,axis=0))
