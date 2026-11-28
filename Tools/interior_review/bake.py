"""Four local DBuffer masks and one finite fuel bed. No runtime noise or global screen effects."""
from pathlib import Path
import numpy as np
from scipy import ndimage as nd
from scipy.spatial import cKDTree
from PIL import Image
root=Path(__file__).resolve().parents[2];out=root/'SourceArt/interior_finish';out.mkdir(exist_ok=True);gen=np.random.default_rng(16247);n=512
Y,X=np.mgrid[:n,:n]/(n-1);h=1-Y;xx=X*2-1
clip=lambda x: np.clip(x,0,1)
def ss(a,b,x):
    f=clip((x-a)/(b-a));return f*f*(3-2*f)
def field(size):
    a=nd.zoom(gen.normal(0,1,(size,size)),n/size,order=3,mode='wrap');return np.clip(a,-2,2)*.5
broad,edge,grain=field(8),field(36),field(132);noise=.52*broad+.29*edge+.19*grain
fade=(1-ss(.77,.99,abs(xx)))*ss(.005,.11,h)*(1-ss(.75,.99,h));soot=0
for offset,dy,shear in [(-.36,.02,.10),(.04,.16,-.06),(.34,.04,-.13)]:
    up=np.maximum(h-dy,0);drift=offset+.075*np.sin(7*up+offset)+shear*up+(.015+.065*up)*broad
    soot+=np.exp(-((xx-drift)/(.065+.34*up))**2)*ss(0,.115,up)*(1-.70*up)
soot=clip(soot*(.83+.77*noise))*fade
hearth=fade*clip((.26+.90*np.exp(-((xx-.16*np.sin(4*h)-.09*broad)/(.30+.45*h))**2))*(.76+.54*noise))*ss(0,.20,h)
# A broken remnant of lime and evaporated moisture, with a salt fringe. Not an airbrushed dirt rectangle.
fringe=.23+.10*broad+.068*edge+.075*np.cos(4.7*xx);margin=(1-ss(.6,1,abs(xx)))*ss(.0,.045,h)
lime=margin*clip(.46*(1-ss(fringe-.10,fringe+.07,h))+.58*np.exp(-((h-fringe)/(.03+.015*(grain+1)))**2))*(.74+.40*grain)
for name,m in [('ChoirSmoke',soot),('Fireback',hearth),('LimeFringe',lime)]:Image.fromarray(np.uint8(clip(m)*255)).save(out/('T_'+name+'.png'))
# A unique 40x90 cm bed. Nearest irregular charcoal chunks meet at hot fissures, not on a tiled grid.
seeds=gen.uniform([-.2,-.2],[1.2,1.2],(175,2));q=np.column_stack(((X+.011*edge+.016*broad).ravel(),(Y+.005*edge).ravel()));dist,ix=cKDTree(seeds*[1,2.25]).query(q*[1,2.25],k=2);gap=((dist[:,1]-dist[:,0]).reshape(n,n));rng=gen.random(len(seeds))[ix[:,0]].reshape(n,n);rim=np.sqrt(((X-.49)/.50)**2+((Y-.49)/.51)**2);inside=1-ss(.82,1.05,rim+noise*.11);fracture=(1-ss(.003,.036,gap))*(.32+.68*ss(.20,.75,rng+.42*noise));heat=clip((fracture+ .14*ss(.60,.80,rng))*inside*(.78+.52*broad));ash=clip(.30+.22*grain+.22*broad+.40*rng-.42*heat);relief=clip((.16+.84*ss(.0,.075,gap))*(.71+.29*rng)+.08*grain);Image.fromarray(np.uint8(np.stack((heat,ash,relief,inside),-1)*255)).save(out/'T_FuelBed.png')
