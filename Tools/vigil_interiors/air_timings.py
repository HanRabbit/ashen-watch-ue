"""Pair the exact same packaged scene with & without the bounded aperture volume draws."""
import csv, json, statistics as st, sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'ash_motion_finish'))
from performance import read_samples
p=Path(sys.argv[1]); data={}
for name in ['cellar-stair','west-light']:
    out={}; identity=None
    for variant in ['on-a','off-a','off-b','on-b']:
        d=p/(name+'-'+variant); assert (d/'result.txt').read_text().startswith('PASS ')
        signature=tuple((d/f).read_bytes() for f in ['archive-identity.json','renderer.txt','views.csv']); assert identity is None or identity==signature; identity=signature
        # Exclude the first view's screenshot and warm-up. Screenshots are requested only
        # after >=48 frames AND two seconds. Captures from these repeated cameras never cut viewpoint.
        rows=read_samples(d/'geometry-residency.csv',['FrameTime','GPUTime']); assert len(rows)>=156
        sample=rows[50:82]; assert min(g for w,g in sample)>0
        out[variant]={'gpu_median_ms':round(st.median(g for w,g in sample),3),'frame_median_ms':round(st.median(w for w,g in sample),3)}
    data[name]=out
print(json.dumps(data,indent=2))
