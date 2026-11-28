"""Source-free environment from Web's day probe in src/render/sky.ts. Linear RGBE, not a tonemapped screenshot.
No sun, stars or orange evening key baked into the indirect/specular lighting. Only the visible sky animates.
"""
from pathlib import Path
import math as m
from struct import pack

def mix(a,b,t): return a+(b-a)*t
def mix3(a,b,t): return tuple(mix(x,y,t) for x,y in zip(a,b))
def smooth(a,b,x):
    t=max(0,min(1,(x-a)/(b-a)));return t*t*(3-2*t)
def color(value):
    def linear(s): return ((s+.055)/1.055)**2.4 if s>.04045 else s/12.92
    return tuple(linear(((value>>shift)&255)/255) for shift in (16,8,0))
def hash21(x,y):
    x=(x*123.34)%1;y=(y*456.21)%1;v=x*(x+45.32)+y*(y+45.32);return ((x+v)*(y+v))%1
def noise(x,y):
    i,j=m.floor(x),m.floor(y);a,b=smooth(0,1,x-i),smooth(0,1,y-j)
    return mix(mix(hash21(i,j),hash21(i+1,j),a),mix(hash21(i,j+1),hash21(i+1,j+1),a),b)
def fb3(x,y):
    n,w=0,.6
    for _ in range(3): n+=w*noise(x,y);x=x*2.11+7.3;y=y*2.11+7.3;w*=.5
    return n
def fb5(x,y):
    n,w=0,.55
    for _ in range(5):n+=w*noise(x,y);x,y=(.8*x+.6*y)*2.03+11.7,(-.6*x+.8*y)*2.03+11.7;w*=.5
    return n
zen,horizon,ground,lit,dark=map(color,(0xb1bdc8,0xcbd2da,0x504c46,0xcbd3dc,0x7e8a98))
def evaluate(x,h,z):
    c=mix3(ground,mix3(horizon,zen,max(h,0)**.55),smooth(-.25,0,h))
    if h<=-.025:return c
    p=.02+.5*(h+m.sqrt(h*h+.006))+.39;u,v=x/p,z/p
    c=mix3(c,mix3(horizon,lit,.35),smooth(.55,.95,fb3(u*.45+2.3,v*.45+2.3))*.22*smooth(-.02,.12,h))
    u,v=u*2+2.1,v*2+1.7;wx,wy=fb3(u*1.4+1.7,v*1.4+1.7),fb3(u*1.4+9.2,v*1.4+9.2)
    density=.65*fb5(u*1.8+.4*wx,v*1.8+.4*wy)+.35*fb3(u*3.2+.6*wx,v*3.2+.6*wy);lo=.60-.85*.23
    alpha=(1-m.exp(-max(density-lo,0)*19))*smooth(-.025,.08,h)
    dx=-4*(fb3((u+.085)*1.8,v*1.8)-fb3((u-.085)*1.8,v*1.8)); dz=-4*(fb3(u*1.8,(v+.085)*1.8)-fb3(u*1.8,(v-.085)*1.8))
    lam=max(0,min(1,(dx*-.58+.40*.68+dz*-.42)/m.sqrt(dx*dx+.16+dz*dz)/m.sqrt(.58**2+.68**2+.42**2)))
    return mix3(c,mix3(dark,lit,(.12+.64*lam)*mix(.52,1,smooth(0,.65,h))*mix(1,.54,smooth(lo,lo+.25,density))),alpha)

def bake(path):
    w,h=256,128;path.parent.mkdir(parents=True,exist_ok=True)
    with path.open('wb') as file:
        file.write(f'#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y {h} +X {w}\n'.encode())
        for y in range(h):
            lat=m.pi*(.5-(y+.5)/h);line=[]
            for x in range(w):
                lon=2*m.pi*((x+.5)/w-.5);rgb=evaluate(m.cos(lat)*m.cos(lon),m.sin(lat),m.cos(lat)*m.sin(lon)); mant,exp=m.frexp(max(rgb));line.append((*[int(c*m.ldexp(256,-exp)) for c in rgb],128+exp))
            file.write(pack('>BBH',2,2,w))
            for channel in zip(*line):
                for i in range(0,w,128): seg=channel[i:i+128];file.write(bytes((len(seg),*seg)))
if __name__=='__main__':bake(Path(__file__).resolve().parents[2]/'SourceArt/three/weather/AshDayProbe.hdr')
