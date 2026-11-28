"""Test whether sunlight can leave a gatehouse window from its *interior mouth*.
Glass transmits for this test; stone, reveals and iron block rays. Static GLB
geometry only. This measures possible DIRECT sun, not sky irradiance or UE GI.
"""
from pathlib import Path
import json
import sys
import numpy as np
TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS / 'cinematic_glass'))
from trace_aperture import extract, intersect


def audit():
    tris, names, _ = extract()
    keep = ~np.isin(names, ['architecture_0', 'architecture_1'])
    tri = tris[keep]
    lo, hi = tri.min(axis=1), tri.max(axis=1)
    angles = json.loads((TOOLS/'cinematic_chapel_daylight/windows.json').read_text())['sun_angles']
    result = {}
    for label, x, y, bottom, spring, normal in [('court', -2, .005, 1.43, .87, -1), ('rear', .6, 7.935, 1.46, .97, 1)]:
        # Pointed arch: conservative inscribed samples above the spring. Grid is fixed.
        origins = np.array([(x+dx, y, bottom+h) for dx in np.linspace(-.405,.405,13)
                            for h in np.linspace(.035,spring+.46,21) if h < spring+.48*(1-abs(dx)/.43)])
        for key in angles:
            if key['key'] not in ('morning','day'): continue
            d=np.array(key['sun_direction_ue']); d=d/np.linalg.norm(d)
            outward = d[1]*normal > 0
            sweep=np.concatenate((origins,origins+d*75))
            region=((hi>=sweep.min(axis=0))&(lo<=sweep.max(axis=0))).all(axis=1)
            hits=intersect(tri[region],d,origins) if outward else []
            result[f'{label}/{key["key"]}']={'samples':len(origins),'faces_sun':bool(outward),
                'clear_to_sun_75m':sum(t>=75 for _,t in hits)}
    return result

if __name__=='__main__': print(json.dumps(audit(),indent=2))
