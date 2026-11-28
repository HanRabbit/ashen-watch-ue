#!/usr/bin/env python3
"""Compare the six additional horizon/choir cameras, including two at player eye height."""
import argparse,json
from pathlib import Path
from gallery_report import load
from make_report import sheet
p=argparse.ArgumentParser(description=__doc__)
for n in ['before','after','out']:p.add_argument(n,type=Path)
a=p.parse_args();b=load(a.before,False);c=load(a.after,True)
assert b['cameras']==c['cameras'] and b['renderer']['viewport']==c['renderer']['viewport']
for k in ['GI','VolumetricFog','ShadowQuality','AAQuality','ScreenPercentage','VSync']:assert b['renderer'][k]==c['renderer'][k],k
a.out.mkdir(exist_ok=True,parents=True)
sheet(a.before,a.after,a.out/'horizon.jpg',[('crest-ground','COURTYARD / GROUND EYE'),('crest-parapet','EAST WALKWAY / PLAYER EYE HEIGHT'),('crest-panorama','VALLEY / ART VIEW')]);sheet(a.before,a.after,a.out/'choir-hanging.jpg',[('choir-axial','CENTRE AISLE / APPROACH'),('choir-hanging','EMBROIDERY / EAST WALL')]);(a.out/'additional-gallery.json').write_text(json.dumps({'before':b,'after':c},indent=2)+'\n')
