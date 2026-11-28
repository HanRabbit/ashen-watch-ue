"""Check Web scan bytes, ARM packing, exported floor size/phase and the two live renderers.
Usage: python Tools/spawn_floor/verify.py <review-run> <output-dir> (numpy + Pillow)
"""
from hashlib import sha256
from io import BytesIO
import csv, json, math, re, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw

root=Path(__file__).resolve().parents[2]; run=Path(sys.argv[1]); out=Path(sys.argv[2]);out.mkdir(exist_ok=True,parents=True)
sys.path.insert(0,str(root/'Tools/cinematic_chapel_daylight'))
from inspect_chapel_windows import read_glb, accessor
sys.path.insert(0,str(root/'Tools/cinematic_surfaces'))
from prepare_textures import validate_arm
sys.path.insert(0,str(root/'Tools/cinematic_review'))
from check_package import inspect_log

scan='worn_tile_floor'; orig=root.parent/'ashen-watch/public/textures'; stage=root/'SourceArt/cinematic_surfaces'/scan
webmaps={role:orig/f'{scan}_{role}.jpg' for role in ('diff','nor','ao','rough')}
for role in ('diff','nor'): assert (stage/webmaps[role].name).read_bytes()==webmaps[role].read_bytes()
validate_arm(webmaps['ao'],webmaps['rough'],stage/f'{scan}_arm.png')

doc,buf=read_glb(root/'SourceArt/three/architecture.glb')
def exported(name):
    mids=[i for i,m in enumerate(doc['materials']) if m['name']==name];assert len(mids)==1
    parts=[p for m in doc['meshes'] for p in m['primitives'] if p['material']==mids[0]];assert len(parts)==1
    return doc['materials'][mids[0]],parts[0]

def embedded(material):
    at=material['pbrMetallicRoughness']['baseColorTexture']; im=doc['images'][doc['textures'][at['index']]['source']]
    view=doc['bufferViews'][im['bufferView']]; start=view.get('byteOffset',0)
    return Image.open(BytesIO(buf[start:start+view['byteLength']])).size

floor,prim=exported('architecture_15'); rug,_=exported('architecture_16')
assert embedded(floor)==(256,256) and embedded(rug)==(256,384)
assert rug['alphaMode']=='MASK' and abs(rug['alphaCutoff']-.4)<1e-5
attr=prim['attributes']; top=accessor(doc,buf,attr['NORMAL'])[:,1]>.99
pos=accessor(doc,buf,attr['POSITION'])[top]; uv=accessor(doc,buf,attr['TEXCOORD_0'])[top]
assert len(pos)==4 and np.allclose(pos[:,1],.005)
assert np.allclose(np.ptp(pos,axis=0),[7,0,8.5]) and np.allclose(uv,np.column_stack(((pos[:,0]+3.5)/2,(8.5-pos[:,2])/2)))

reads=json.loads((run/'web/web.json').read_text()); shots={r['name']:r for r in reads}
rows=[r for r in csv.reader((run/'ue-web-lens/views.csv').read_text().splitlines()) if r and not r[0].startswith('#')]
pages=[]
for name,*vs in rows:
    x,y,z,lx,ly,lz,hfov=map(float,vs); obs=shots[name];mat=obs['scans'][0];v=obs['vfov']
    assert obs['phase']=='tutorial' and mat['map']['file']==webmaps['diff'].name
    for k,role in [('map','diff'),('aoMap','ao'),('normalMap','nor'),('roughnessMap','rough')]:
        assert (mat[k]['file'],mat[k]['width'],mat[k]['height'])==(webmaps[role].name,1024,1024)
    assert np.allclose(obs['pos'],[x/100,z/100,-y/100]) and np.allclose(obs['look'],[lx/100,lz/100,-ly/100])
    assert abs(math.degrees(2*math.atan(16/9*math.tan(math.radians(v/2))))-hfov)<.0001
    page=Image.new('RGB',(1280,384),(20,22,24)); label=ImageDraw.Draw(page)
    for i,(d,s) in enumerate([('web','Web original'),('ue-web-lens','UE5 / packaged Metal')]):
        with Image.open(run/d/(name+'.png')) as image:
            assert image.size==(1280,720); page.paste(image.convert('RGB').resize((640,360),Image.Resampling.LANCZOS),(640*i,0))
        label.text((640*i+10,366),f'{s}   /   {name}',fill='white')
    pages.append((name,page))
assert len(pages)==2
sheet=Image.new('RGB',(1280,768));
for j,(_,page) in enumerate(sorted(pages,reverse=True)): sheet.paste(page,(0,384*j))
sheet.save(out/'web-and-ue.jpg',quality=95,subsampling=0)
results={}
for stage in ('after','ue-web-lens'):
    assert (run/stage/'result.txt').read_text().startswith('PASS ')
    log=(run/stage/'game.log').read_text(errors='replace');results[stage]=inspect_log(log,require_warden=True)
    flags=re.findall(r'ASH_GATE_FLAGS_BOUND renderer=([^ ]+) slot=(\d+) scan=worn_tile_floor repeat_cm=200',log)
    assert len(flags)==1 and flags[0][0]=='SM_AW_Scene_Architecture_OpaqueNanite';results[stage]['draw_slot']=int(flags[0][1])
assert (run/'before/views.csv').read_bytes()==(run/'after/views.csv').read_bytes()
assert (run/'before/renderer.txt').read_bytes()==(run/'after/renderer.txt').read_bytes()
# Do not certify the earlier render if a new cook was produced between runs.
identity=(run/'after/archive-identity.json').read_bytes()
assert identity==(run/'ue-web-lens/archive-identity.json').read_bytes()
smoke=(run/'smoke.log').read_text()
smoke_root=Path(re.search(r'^Packaged Metal smoke report: (.+)$',smoke,re.M).group(1))/'route'
assert identity==(smoke_root/'archive-identity.json').read_bytes()
assert (smoke_root/'result.txt').read_text().startswith('PASS opened chapel door')
results['on_foot']=inspect_log((smoke_root/'game.log').read_text(errors='replace'),require_warden=True)
report={
    'web_revision':(run/'web-base/commit.txt').read_text().strip(), 'web_probe':reads,
    'source_sha256':{r:sha256(p.read_bytes()).hexdigest() for r,p in webmaps.items()},
    'original_glb_pixel_size':dict(flags=list(embedded(floor)),rug=list(embedded(rug))),
    'floor_extent_m':[7,8.5], 'uv0':uv.tolist(), 'repeat_m':2, 'matched_cameras':rows,
    'packaged_checks':results,
    'editor_regression':re.search(r'\d+ tests passed: [^\n]+',(run/'test.log').read_text()).group(),
    'route':smoke, 'cook':json.loads(identity), 'captures':str(run),
}
(out/'run.json').write_text(json.dumps(report,indent=2)+'\n')
print('PASS: four source maps, UV0 scale and direction, two real renderers and matched-lens views')
