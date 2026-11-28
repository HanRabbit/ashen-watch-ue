"""Make a private response atlas, not another dye pass or replacement body. Coordinates in rest metres.
Use the original (pre-dye) palette to distinguish brown hide from blue cloth, in combination with
hardware, roughness and cut of the garment. Use the live UV topology to stamp optical wear once.
"""
import io, sys, json, hashlib
from pathlib import Path
import numpy as np
from scipy import ndimage as nd
from PIL import Image
root=Path(__file__).resolve().parents[2]; sys.path.insert(0,str(root/'Tools/cinematic_chapel_daylight'))
from inspect_chapel_windows import read_glb,accessor
out=root/'SourceArt/characters/warden/textile';out.mkdir(exist_ok=True)
g,b=read_glb(root/'SourceArt/characters/warden/VeiledWatchRig.glb');p=g['meshes'][0]['primitives'][0];at=p['attributes'];uv=accessor(g,b,at['TEXCOORD_0']);pos=accessor(g,b,at['POSITION']); tri=accessor(g,b,p['indices']).reshape(-1,3)
def img(name):
    e=next(i for i in g['images'] if i['name']==name);v=g['bufferViews'][e['bufferView']];o=v.get('byteOffset',0);return Image.open(io.BytesIO(b[o:o+v['byteLength']])).convert('RGB')
def smooth(a,b,x):
    t=np.clip((x-a)/(b-a),0,1);return t*t*(3-2*t)
N=2048; P=np.zeros((N,N,3),np.float32);used=np.zeros((N,N),bool)
# Barycentric interpolation, including small triangles on either side of a sewn seam.
for face in tri:
    a,b1,c=uv[face]*N-.5; e=b1-a; f=c-a;det=e[0]*f[1]-e[1]*f[0];
    if abs(det)<1e-7:continue
    x0,y0=np.maximum(np.ceil(np.minimum(np.minimum(a,b1),c)),0).astype(int);x1,y1=np.minimum(np.floor(np.maximum(np.maximum(a,b1),c)),N-1).astype(int)
    if x0>x1 or y0>y1:continue
    yy,xx=np.ogrid[y0:y1+1,x0:x1+1];x=xx-a[0];y=yy-a[1];u=(x*f[1]-y*f[0])/det;v=(e[0]*y-e[1]*x)/det;k=1-u-v;m=(k>=0)&(u>=0)&(v>=0);s=np.s_[y0:y1+1,x0:x1+1];used[s]|=m;P[s][m]=k[m,None]*pos[face[0]]+u[m,None]*pos[face[1]]+v[m,None]*pos[face[2]]
yx=nd.distance_transform_edt(~used,return_distances=False,return_indices=True);P=P[tuple(yx)];x,y,z=np.moveaxis(P,-1,0);col=np.asarray(img('texture_diffuse').resize((N,N),Image.Resampling.BOX),dtype=float);mr=np.asarray(img('texture_metallic-texture_roughness').resize((N,N),Image.Resampling.BOX),dtype=float)
red=col[...,0]-col[...,2];hide=smooth(5,27,red);metal=smooth(27,100,mr[...,2]);base=smooth(180,231,mr[...,1])*(1-hide)*(1-metal)
# Exclude boots, mitts, belt drops and pouch; don't put cloth on the brass buckle or fill the face.
boots=1-smooth(-.735,-.62,y);mitt=smooth(.235,.287,abs(x))*(1-smooth(-.08,-.035,y));pouch=smooth(.174,.212,x)*smooth(.076,.12,z)*(1-smooth(-.045,.05,y))*smooth(-.24,-.19,y)
belt=(1-smooth(.014,.032,np.abs(y-.10)))*smooth(.075,.115,np.sqrt(x*x+z*z));face=(1-smooth(.065,.11,abs(x)))*smooth(.58,.625,y)*(1-smooth(.79,.85,y))*smooth(.024,.075,z)
wool=base*(1-np.maximum.reduce([boots,mitt,pouch,belt]));wool*=1-.68*face
# Subtle tailoring at a readable scale: compressed pile at the hem, shoulders and fold valleys.
angle=np.arctan2(x,z); lower=(1-smooth(-.23,.13,y))*smooth(-.715,-.58,y); hood=smooth(.47,.64,y); wind=angle+.20*np.sin(2.7*y+angle*2)+.11*y
fold=lower*(.55*np.cos(7*wind+2*y)+.30*np.cos(4*angle-3.8*y)+.15*np.cos(11*wind)) + hood*(.5*np.cos(3*angle+4.5*y)+.3*np.cos(6*angle-3*y));fold=np.clip(fold,-1,1)
hem=(1-smooth(.012,.09,abs(y+.573+.026*np.cos(angle*3))))*lower; shoulder=np.exp(-((y-.41)/.14)**2)*smooth(.10,.23,abs(x)); worn=np.clip(.66*hem+.38*shoulder+.16*smooth(.35,.92,fold),0,1)
resp=np.stack([wool,.5+.45*fold,worn],-1); assert np.mean(wool[used&(y>.8)])>.73 and np.mean(wool[used&(y<-.78)])<.05
# One linear sample carries scanned yarn slopes, value and roughness; UE builds the mip chain.
f=root.parent/'ashen-watch/public/models/characters';read=lambda s:Image.open(f/('fabric_'+s+'.jpg')).convert('RGB').resize((1024,1024),Image.Resampling.BICUBIC)
n=np.asarray(read('normal'));l=np.asarray(read('color').convert('L'));r=np.asarray(read('rough').convert('L'));Image.fromarray(np.stack((n[...,0],255-n[...,1],l,r),axis=2)).save(out/'T_WardenYarn.png')
# Broad tailoring is optical relief (no displacement/silhouette change). Branching bias
# folds run out below the belt. The hood has two oblique tucks, not parallel bands.
def gauss(v,w): return np.exp(-.5*(v/w)**2)
low=smooth(-.69,-.53,y)*(1-smooth(.03,.17,y)); rear=1-smooth(.045,.16,z)
fan=angle+.21*np.sin(2.7*y+angle*2)+.11*y
# Two tension lines start below the belt and fan towards the rear and side. Unequal
# widths and a slack panel between them replace evenly spaced radial corrugation.
wrap=lambda a: np.arctan2(np.sin(a),np.cos(a))
fall=low*(.0063*gauss(wrap(fan-2.30-.82*y),.29)-.0035*gauss(wrap(fan-1.77-.70*y),.22)
          +.0049*gauss(wrap(fan+2.49+1.10*y),.34)-.0028*gauss(wrap(fan+1.85+.26*y),.26))
side=smooth(.04,.12,abs(x)); hoodzone=smooth(.42,.58,y)*(1-smooth(.84,.94,y))
hoodfall=hoodzone*side*(.0044*gauss(y-.65-.42*z-.19*x,.024)-.0031*gauss(y-.605-.48*z-.19*x,.019)+.0028*gauss(y-.73+.30*z-.12*x,.027))
# A single woven reinforcement on the inside back quarter of the travelling coat.
# Broken saddle stitches follow three edges; keep the front veil and hardware unstitched.
u=(x+.094)+.14*(y+.412);v=(y+.413)-.09*(x+.094)
# Rounded-over repair, bias cut, one frayed corner. The seam disappears along the
# side folded under; a uniform bright rectangle reads as a decal on a smooth coat.
u=u+.12*v+.0023*np.sin(71*v+.3);v=v+.003*np.sin(57*u+.2)
kx=abs(u)-.039;ky=abs(v)-.045
D=np.hypot(np.maximum(kx,0),np.maximum(ky,0))+np.minimum(np.maximum(kx,ky),0)-.007
D+=.007*gauss(u+.031,.014)*gauss(v-.039,.021)+.0018*np.sin(87*v+111*u)
patch=(1-smooth(-.004,.003,D))*rear*low
edge=gauss(D+.001,.0024)*rear*low
along=np.where(abs(u)-.047>abs(v)-.055,v,u);stitch=(.5+.5*np.cos(along*2*np.pi/.009))**1.35
thread=edge*(.28+.72*stitch)*(1-.94*smooth(.024,.051,u))*(.52+.48*gauss(v+.026,.046))
# Slightly raised turnover along the lower hem, interrupted where the fabric was rubbed.
hemline=y+.564+.023*np.cos(angle*3)+.012*np.sin(4*angle)
thread+=.60*gauss(hemline,.0026)*(.5+.5*np.cos(angle*125+3*np.sin(3*angle)))**1.1*low
height=(fall+hoodfall+.0009*patch+.0008*thread)*wool
# Vertex displacement is for broad cloth tension only. Do not lift the visor, shoes,
# arm hardware or needlework. 128 is an exact neutral byte (not 127.5).
hat=hoodfall*side*(1-smooth(-.015,.035,z)); physical=np.clip((fall+hat)*wool,-.006,.006)
resp[...,1]=(128.+127*physical/.006)/255
Image.fromarray(np.round(np.clip(resp[tuple(yx)],0,1)*255).astype('uint8')).save(out/'T_WardenTailoring.png')
# Approximate the change in metric height per metre of surface in texture tangent space.
# Reject across-island finite differences; seam padding comes from the nearest covered texel.
def deriv(ax):
    f=np.roll(P,-1,axis=ax)-P;b=P-np.roll(P,1,axis=ax);a=np.linalg.norm(f,axis=-1);c=np.linalg.norm(b,axis=-1)
    k=(a>.00025)&(a<.005);j=(c>.00025)&(c<.005);hf=np.roll(height,-1,axis=ax)-height;hb=height-np.roll(height,1,axis=ax)
    return np.clip((k*hf+j*hb)/np.maximum(a*k+c*j,.00025),-.72,.72)
du,dv=deriv(1),deriv(0)
# R/G: unpack to signed garment-scale normal slope. B: dark patch / rubbed yarn value.
# A: only stitched thread, not the whole patch. No extra geometric pass or opacity card.
dye=.50+ .16*fold - .065*patch + .042*np.sin(37*x+2*np.sin(31*y))*np.sin(48*y+19*z)
seams=np.stack([.5-.5*du,.5-.5*dv,np.clip(dye,0,1),np.clip(thread*wool,0,1)],-1)[tuple(yx)]
Image.fromarray(np.uint8(np.round(seams*255))).save(out/'T_WardenSeams.png')
(out/'source.json').write_text(json.dumps({'source':'ambientCG Fabric030, CC0; same scans as Web wardrobe','source_hashes':{s:hashlib.sha256((f/('fabric_'+s+'.jpg')).read_bytes()).hexdigest() for s in ['normal','color','rough']},'unique_atlas':'R textile, G signed 6 mm skinned relief (128=0), B wear; separate 2K RGBA reinforcement, drape slopes and stitch atlas','swatch':'R/G tangent slope (UE convention), B yarn value, A roughness','mask_stats':{k:(float(np.mean(wool[used&m])) if np.any(used&m) else None) for k,m in [('hood',y>.80),('boots',y<-.78),('hide',hide>.99),('metal',metal>.97)]}},indent=2)+'\n')
print('WARDEN_TEXTILE_BAKE_OK')
