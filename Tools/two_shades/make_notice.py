"""Print one original foundry plate on rag stock; the same engraving is used by the HUD."""
from pathlib import Path
from subprocess import run
import numpy as np
from PIL import Image, ImageFont, ImageDraw
from scipy.ndimage import gaussian_filter
out=Path(__file__).resolve().parents[2]/'SourceArt/watch_folio/duty'
run(['rsvg-convert','-w','1024','-h','1024','--keep-aspect-ratio','-o',str(out/'T_BellSection.png'),str(out/'bell-section.svg')],check=True)
plate=Image.open(out/'T_BellSection.png').convert('RGBA'); plate=plate.crop(plate.getbbox()); ui=Image.new('RGBA',(1024,1024),(255,255,255,0)); plate.thumbnail((930,960)); ui.paste(plate,((1024-plate.width)//2,(1024-plate.height)//2)); ui.save(out/'T_BellSection.png')
r=np.random.default_rng(1843); n=1024; y,x=np.mgrid[0:n,0:n]; v=r.normal(0,1,(n,n)); low=gaussian_filter(v,29);low/=low.std(); fiber=gaussian_filter(v,(.52,3.8)); crease=np.exp(-((y-664-2*np.sin(x/76))/2.5)**2)*.42+np.exp(-((x-757-y*.027)/3)**2)*.21; edge=np.minimum.reduce((x,y,n-1-x,n-1-y)); shade=low*1.9+fiber*6+v*1.6-12*np.exp(-edge/18)-crease*15
im=Image.fromarray(np.clip(np.array([190,176,144])+shade[:,:,None],0,255).astype('uint8'));d=ImageDraw.Draw(im); ink=(57,48,36);faint=(108,89,66);rust=(124,62,45); serif=out.parent/'Serif/WatchRegister.otf'; font=lambda s:ImageFont.truetype(str(serif),s); chinese=lambda s:ImageFont.truetype('/System/Library/Fonts/Supplemental/Songti.ttc',s)
def txt(pos,text,s,c=ink,cn=False):d.text(pos,text,font=(chinese if cn else font)(s),fill=c,anchor='lt')
d.line((74,73,946,73),fill=ink,width=4);d.line((74,82,946,82),fill=faint,width=1);txt((76,104),'GATEHOUSE   /   NIGHT REGISTER',25);txt((814,103),'Nº  07',28);txt((69,163),'晨钟值令',86,cn=True);txt((71,269),'OFFICIUM  VIGILIAE',20);d.line((74,311,946,311),fill=faint,width=2)
p=ui.resize((521,558),Image.Resampling.LANCZOS);im.paste(ink,(88,330,609,888),p.getchannel('A'));d.line((635,353,635,840),fill=faint,width=1);txt((669,369),'TAB.  VII',27,rust);txt((670,428),'钟体剖面',43,cn=True);txt((670,502),'i.     冠耳',30,cn=True);txt((670,559),'ii.    音环',30,cn=True);txt((670,616),'iii.   钟舌',30,cn=True);d.line((669,697,900,697),fill=faint,width=2);txt((670,728),'祭台匣入夜启封',26,cn=True);txt((670,779),'晨曦复钟',34,rust,cn=True);d.line((74,892,946,892),fill=ink,width=3);txt((76,917),'礼拜堂祭台   ／   门房晨钟',32,cn=True);txt((861,918),'VII',32);# This migrated glTF plane has a bottom-origin V on its paper slot.
im.transpose(Image.Transpose.FLIP_TOP_BOTTOM).save(out/'T_DutyNotice.png')
h=gaussian_filter(v,(.8,2.4))*.16+low*.09-crease*.8;dy,dx=np.gradient(h);normal=np.stack((-dx,np.array(dy),np.ones_like(dx)),axis=-1);normal/=np.linalg.norm(normal,axis=-1,keepdims=True);normal[:,:,1]*=-1;Image.fromarray(np.uint8((normal*.5+.5)*255)).transpose(Image.Transpose.FLIP_TOP_BOTTOM).save(out/'T_DutyNotice_N.png')
