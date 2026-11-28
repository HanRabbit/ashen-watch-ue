"""Build two buried masonry shoulder seals from the imported glass contours.
Only fills the portion of the rough rectangular cut OUTSIDE the pointed panes;
keeps the visible reveal, sill, glazing and lead untouched. GLB metres, Y-up.
"""
from pathlib import Path
import json, struct, sys
import numpy as np
ROOT=Path(__file__).resolve().parents[2]; sys.path.insert(0,str(ROOT/'Tools/cinematic_chapel_daylight'))
from inspect_chapel_windows import read_glb, accessor


def build():
    g,b=read_glb(ROOT/'SourceArt/three/architecture.glb');pos=[]; norm=[];uv=[]
    def quad(a,b,c,d):
        for tri in ((a,b,c),(a,c,d)):
            t=np.array(tri);n=np.cross(t[1]-t[0],t[2]-t[0]);ln=np.linalg.norm(n)
            if ln<1e-8:continue
            pos.extend(tri);norm.extend([n/ln]*3);uv.extend([[p[0]/2.2,p[1]/2.2] for p in tri])
    for mat,xc,top in [('architecture_0',-2.,2.89),('architecture_1',.6,3.02)]:
        p,= [p for p in g['meshes'][0]['primitives'] if g['materials'][p['material']]['name']==mat]
        verts=np.unique(accessor(g,b,p['attributes']['POSITION']),axis=0)
        assert len(verts)==19 and np.ptp(verts[:,2])<1e-5
        edge=sorted((float(x),float(y)+.003) for x,y,z in verts if y>verts[:,1].min()+.01)
        rim=[(xc-.45,edge[0][1]),*edge,(xc+.45,edge[-1][1])];z=float(verts[0,2]);za=z-.007;zb=z+.007
        for (x,y),(v,w) in zip(rim,rim[1:]):
            quad((x,y,zb),(v,w,zb),(v,top,zb),(x,top,zb))
            quad((x,top,za),(v,top,za),(v,w,za),(x,y,za))
            quad((x,y,za),(v,w,za),(v,w,zb),(x,y,zb))
            quad((x,top,zb),(v,top,zb),(v,top,za),(x,top,za))
        for i,k in [(0,-1),(-1,1)]:
            x,y=rim[i]; vs=[(x,y,za),(x,y,zb),(x,top,zb),(x,top,za)];quad(*(vs if k<0 else vs[::-1]))
    raw=bytearray(); views=[]; acc=[]
    for a,typ in [(pos,'VEC3'),(norm,'VEC3'),(uv,'VEC2')]:
        v=np.asarray(a,dtype='<f4'); views.append({'buffer':0,'byteOffset':len(raw),'byteLength':v.nbytes,'target':34962}); raw.extend(v.tobytes());acc.append({'bufferView':len(views)-1,'componentType':5126,'count':len(v),'type':typ,'min':v.min(0).tolist(),'max':v.max(0).tolist()})
    doc={'asset':{'version':'2.0'},'scene':0,'scenes':[{'nodes':[0]}],'nodes':[{'mesh':0}],'meshes':[{'primitives':[{'attributes':{'POSITION':0,'NORMAL':1,'TEXCOORD_0':2}}]}],'buffers':[{'byteLength':len(raw)}],'bufferViews':views,'accessors':acc}
    j=json.dumps(doc,separators=(',',':')).encode();j+=b' '*(-len(j)%4);path=ROOT/'Saved/CinematicGeometry/GateShoulders.glb';path.parent.mkdir(exist_ok=True,parents=True)
    path.write_bytes(struct.pack('<4sII',b'glTF',2,28+len(j)+len(raw))+struct.pack('<II',len(j),0x4e4f534a)+j+struct.pack('<II',len(raw),0x004e4942)+raw);print(path)

if __name__=='__main__':build()
