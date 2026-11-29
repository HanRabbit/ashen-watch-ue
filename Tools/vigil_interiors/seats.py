"""Probe rendered GLB triangles, not the simpler simulation boxes (metres, UE axes)."""
from pathlib import Path
import sys
import numpy as np
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'cinematic_glass'))
from trace_aperture import extract, intersect
tri, labels, _ = extract()
lo, hi = tri.min(1), tri.max(1)
for name, origins, ray, reach in (
    ('cellar', [(x,y,-.82) for x in (5.7,6.4,7.2) for y in (-13.78,-15.1)], (0,0,-1), 2.8),
    ('store', [(x,y,-.05) for x in (21.6,22.6,23.7) for y in (-19.3,-20.5)], (0,0,-1), 3.45),
    ('crypt bay', [(x,y,-.25) for x in (18.05,19.2,20.35) for y in (-19.60,-21.78)], (0,0,-1),3.1),
    ('choir side', [(x,-12.15,z) for x in (24.5,25.5,26.5,27.5,28.2) for z in (.67,1.9,2.5)],(0,1,0),1.4),
    ('choir flags', [(x,-11.9,2.16) for x in (24.5,26.5,28.2)], (0,0,-1),2.0),
    ('carved panel', [(29.85,y,z) for y in (-13.94,-13.30,-12.66) for z in (1.72,3.8,4.76)], (1,0,0),1.1),
):
    d=np.array(ray); o=np.array(origins); ends=o+d*reach
    region=((hi>=np.minimum(o,ends).min(0))&(lo<=np.maximum(o,ends).max(0))).all(1)
    print(name,[(tuple(p),str(labels[region][i]),tuple((p+t*d).round(3))) for p,(i,t) in zip(o,intersect(tri[region],d,o))])
