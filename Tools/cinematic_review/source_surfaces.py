#!/usr/bin/env python3
"""Describe the delivered gathering of source meshes without confusing triangle count with art approval."""
import argparse,struct,json,hashlib,io
from pathlib import Path
from PIL import Image
from statistics import median

def describe(p):
    data=p.read_bytes(); n=struct.unpack_from('<I',data,12)[0];g=json.loads(data[20:20+n]);buf=memoryview(data)[28+n:];vox=g['accessors']
    tris=sum(vox[t['indices']]['count']//3 for m in g['meshes'] for t in m['primitives'] if t.get('mode',4)==4)
    mats=[]
    for m in g.get('materials',[]):
        pbr=m.get('pbrMetallicRoughness',{});rec={};
        for kind,info in [('base',pbr.get('baseColorTexture')),('normal',m.get('normalTexture')),('metal_rough',pbr.get('metallicRoughnessTexture'))]:
            if not info: continue
            image=g['images'][g['textures'][info['index']]['source']]; bv=g['bufferViews'][image['bufferView']];start=bv.get('byteOffset',0);raw=buf[start:start+bv['byteLength']]
            with Image.open(io.BytesIO(raw)) as im:
                rec[kind]={'width':im.width,'height':im.height,'sha256':hashlib.sha256(raw).hexdigest()}
                if kind=='metal_rough':
                    c=im.convert('RGB').resize((128,128),Image.Resampling.BOX).split();rec[kind].update(roughness_median=round(median(c[1].tobytes())/255*pbr.get('roughnessFactor',1),3),metallic_median=round(median(c[2].tobytes())/255*pbr.get('metallicFactor',1),3))
        mats.append(rec)
    return {'file':str(p),'triangles':tris,'sha256':hashlib.sha256(data).hexdigest(),'embedded_materials':mats}
if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__);a.add_argument('project',type=Path);a.add_argument('out',type=Path);p=a.parse_args()
    def inside(f): return f.relative_to(p.project)
    records={}
    for sub in ('cinematic_dressing','cinematic_hero'):
        for f in sorted((p.project/'SourceArt'/sub).glob('*.glb')):
            data=describe(f);data['file']=str(inside(f));records[f.stem]=data
    p.out.write_text(json.dumps({'note':'Source measurements, not assertions of cook success or perceived quality. Both WatchHood (raw) and WatchHoodShell (retired face cut) are unused candidates. The original game outfit is mounted.','assets':records},indent=2)+'\n')
