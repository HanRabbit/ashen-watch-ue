"""Offline engraving master. Ships textures, never OS fonts or an SVG runtime."""
from pathlib import Path
import subprocess
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import gaussian_filter
root = Path(__file__).resolve().parents[2] / 'SourceArt/watch_folio'
subprocess.run(['rsvg-convert', '-o', str(root/'T_FolioCuts.png'), str(root/'engraving.svg')], check=True)
im = Image.open(root/'T_FolioCuts.png').convert('RGBA')
def imprint(text, path, size, box, space, index=0):
    # Only these two fixed imprints are typeset. All interactive text is still live.
    font = ImageFont.truetype('/System/Library/Fonts/Supplemental/'+path, size, index=index)
    mask = Image.new('L', (2200, 380)); d = ImageDraw.Draw(mask); x = 0
    for c in text:
        d.text((x, 0), c, font=font, fill=255); x += font.getlength(c) + space
    mask = mask.crop(mask.getbbox()); mask.thumbnail(box[2:],Image.Resampling.LANCZOS)
    im.paste((255,255,255,255), (box[0],box[1],box[0]+mask.width,box[1]+mask.height),mask)
imprint('灰烬守夜','Songti.ttc',200,(264,6,736,174),34,index=3)
imprint('ASHEN WATCH','Baskerville.ttc',44,(270,209,590,28),30)
# Last quadrant: an edge-free optical matte. A single tile can back small text
# over both snowy masonry and black interiors; no four visible panel edges.
v=np.linspace(-1,1,256); xx,yy=np.meshgrid(v,v)
smooth=lambda t: (lambda z: z*z*(3-2*z))(np.clip(t,0,1))
matte=np.ones((256,256,4),dtype='uint8')*255
matte[:,:,3]=255*(1-smooth((abs(xx)-.57)/.43))*(1-smooth((abs(yy)-.35)/.65))
im.paste(Image.fromarray(matte),(768,256))
# Preserve ink coverage at subpixel edges without multiplying it into RGB too.
opacity=im.getchannel('A'); im=Image.new('RGBA',im.size,'white'); im.putalpha(opacity)
im.save(root/'T_FolioCuts.png')
# Continuous colour/opacity field, so the HUD dies into the image without banded
# stacks of translucent rectangles. At its opaque end it doubles as book cloth.
rng = np.random.default_rng(415); h,w = 512,1024
n=rng.normal(size=(h,w)); fiber=gaussian_filter(n,(.5,2))*3+gaussian_filter(n,(3,.45))*1.5
x=np.linspace(0,1,w)[None,:]; y=np.linspace(0,1,h)[:,None]; slow=gaussian_filter(n,14)*95
light=1.5*np.cos(y*2.4)+fiber*.26+n*.28+slow*.25 + (1-x)
rgb=np.stack([v+light for v in (19,20,21)],axis=-1)
u=np.clip((x-.22)/.78,0,1); a=np.broadcast_to((1-u*u*(3-2*u))*255,(h,w))
Image.fromarray(np.dstack([rgb,a]).clip(0,255).astype('uint8')).save(root/'T_FolioInk.png')
