"""Measure contact in the original glTF and emit ONLY the vertex relocations for the two live render LODs."""
from pathlib import Path
import json,sys
import numpy as np
ROOT=Path(__file__).resolve().parents[2];sys.path.insert(0,str(ROOT/'Tools/cinematic_chapel_daylight'))
from inspect_chapel_windows import accessor,read_glb,components
OUT=ROOT/'Saved/ChapelAsh';OUT.mkdir(exist_ok=True,parents=True)
def parts(layer, slot):
    doc,b=read_glb(ROOT/'SourceArt/three'/f'{layer}.glb');out=[]
    for m in doc['meshes']:
        for p in m['primitives']:
            if p['material']!=slot:continue
            v=accessor(doc,b,p['attributes']['POSITION']);ix=(accessor(doc,b,p['indices']) if 'indices' in p else np.arange(len(v))).reshape(-1,3);out.append((v,ix))
    return out

def contact(xmin,y,z,tris):
    a=tris[:,0];u=tris[:,1]-a;v=tris[:,2]-a;det=u[:,1]*v[:,2]-u[:,2]*v[:,1];d=np.where(abs(det)>1e-9,det,1.)
    s=((y-a[:,1])*v[:,2]-(z-a[:,2])*v[:,1])/d;t=(u[:,1]*(z-a[:,2])-u[:,2]*(y-a[:,1]))/d
    valid=(abs(det)>1e-9)&(s>=-1e-6)&(t>=-1e-6)&(s+t<=1.000001);x=(a[:,0]+s*u[:,0]+t*v[:,0])[valid];x=x[(x>=xmin)&(x<13.06)];return min(x) if x.size else None

def run():
    result={};measure=[]
    def add(layer,orig,new):
        for a,b in zip(orig,new):
            if np.max(abs(a-b))<1e-6:continue
            def ue(v):return tuple(round(float(q)*100,4) for q in v[[0,2,1]])
            k=ue(a);v=ue(b);pairs=result.setdefault(layer,{})
            assert k not in pairs or pairs[k]==v;pairs[k]=v
    # Fit the existing raised flagging to its footing; don't move its walkable top or stair noses.
    cnt=0
    for pts,ix in parts('floors',7):
        for c in components(pts,ix):
            if not(np.allclose(c['min'],[11.4,.15,-22],atol=.04) and np.allclose(c['max'],[13,.45,-11],atol=.04)):continue
            v=pts[c['vertices']];base=v[abs(v[:,1]-.15)<1e-4];assert len(base)>=4
            dest=base.copy();dest[:,1]=-.06;add('Floors',base,dest);cnt+=1
    assert cnt==1,cnt
    stone=parts('landmarks',0); wall=np.concatenate([p[ix] for p,ix in stone+parts('architecture',6)]);near=(wall[:,:,0].max(1)>12.4)&(wall[:,:,0].min(1)<13.1)&(wall[:,:,2].min(1)<-14)&(wall[:,:,2].max(1)>-19);wall=wall[near].astype(float)
    shafts=0
    for pp,ix in stone:
        for c in components(pp,ix):
            if not (abs(c['min'][0]-12.48)<.001 and abs(c['min'][1]-.615)<.001 and abs(c['max'][1]-2.865)<.001):continue
            v=pp[c['vertices']];foot=v[abs(v[:,1]-.615)<.0002];d=foot.copy();d[:,1]=.609;add('Landmarks',foot,d);shafts+=1
    assert shafts==4,shafts
    # Each strip is one loose sheet of fabric. Seat its upper edge into a real moulding,
    # keep the hem off the stone and leave the two side-portal strips untouched.
    for slot in (10,11):
        for pp,ix in parts('landmarks',slot):
            for c in components(pp,ix):
                if not (12.5<c['min'][0]<12.56 and -18<c['min'][2]<-14):continue
                v=pp[c['vertices']].copy(); tops=np.unique(v[v[:,1]>c['max'][1]-.015],axis=0); assert len(tops)==2
                tops=tops[np.argsort(tops[:,2])]
                options=[]
                for zz in np.linspace(-.30,.30,61):
                    for yy in (0,.025,.05,.075,.10):
                        hits=[contact(12.40,q[1]+yy,q[2]+zz,wall) for q in tops];
                        if None in hits or np.ptp(hits)>.015:continue
                        dx=float(np.mean(hits)-np.mean(tops[:,0]));options.append((abs(dx)+1.4*abs(zz)+1.7*yy,dx,zz,yy,hits))
                assert options;_,dx,zz,yy,hits=min(options,key=lambda x:x[0]);d=v.copy();bound=np.clip((v[:,1]-c['min'][1])/np.ptp(v[:,1]),0,1);d[:,2]+=zz;d[:,1]+=yy
                # Tilt both top corners flush to the face instead of burying one end of the tie.
                front=np.interp(v[:,2],tops[:,2],hits);d[:,0]=front+.002*bound-.042*(1-bound)+(v[:,0]-np.mean(tops[:,0]))*(1-bound)
                add('Landmarks',v,d);measure.append({'source_top_ue_cm':np.round(np.mean(tops,axis=0)[[0,2,1]]*100,2).tolist(),'anchor_x_shift_cm':round(dx*100,2),'lateral_cm':round(zz*100,2),'up_cm':round(yy*100,2),'seat_depth_cm':.2})
    assert len(measure)==4
    output={k:[[*a,*b] for a,b in v.items()] for k,v in result.items()};(OUT/'vertex-pairs.csv').write_text(''.join(k+','+','.join(map(str,row))+'\n' for k,rows in output.items() for row in rows));(OUT/'contact-measures.json').write_text(json.dumps({'shaft_gap_cm_before_after':[.5,-.1],'platform_underside_cm_before_after':[15,-6],'ribbons':measure},indent=2)+'\n');print({k:len(v) for k,v in output.items()},measure)
if __name__=='__main__':run()
