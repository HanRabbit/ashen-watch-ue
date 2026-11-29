#!/usr/bin/env python3
"""Build three visual-only GLBs in Saved/ThresholdCraft; no Unreal dependency.
Coordinates: glTF metres, (x,y,z) -> UE cm (x,z,y). Stone is relative to
(1280,-1650,45); wood & pins are local to the original gatehouse mesh pivot.
"""
from collections import Counter
from hashlib import sha256
import json
import math
from pathlib import Path
import random
import struct

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'Saved/ThresholdCraft'
SOURCE = ROOT / 'SourceArt/three'
ORIGIN = (12.8, .45, -16.5)


def read_triangles(path, mesh, material):
    raw = path.read_bytes()
    magic, version, size, n, kind = struct.unpack_from('<4s4I', raw)
    assert (magic, version, size, kind) == (b'glTF', 2, len(raw), 0x4E4F534A)
    doc = json.loads(raw[20:20+n])
    binary = memoryview(raw)[28+n:]
    assert all('translation' not in n and 'matrix' not in n and 'scale' not in n and 'rotation' not in n
               for n in doc['nodes'] if n.get('mesh') == mesh)
    p, = [p for p in doc['meshes'][mesh]['primitives'] if doc['materials'][p['material']]['name'] == material]

    def read(i):
        a = doc['accessors'][i]
        v = doc['bufferViews'][a['bufferView']]
        fmt = '<' + {'VEC3': 'fff', 'SCALAR': {5123: 'H', 5125: 'I', 5121: 'B'}.get(a['componentType'], '')}[a['type']]
        start = v.get('byteOffset', 0) + a.get('byteOffset', 0)
        step = v.get('byteStride', struct.calcsize(fmt))
        return [struct.unpack_from(fmt, binary, start + j*step) for j in range(a['count'])]

    pts = read(p['attributes']['POSITION'])
    stream = [pts[i] for (i,) in read(p['indices'])] if 'indices' in p else pts
    assert len(stream) % 3 == 0
    return list(zip(stream[::3], stream[1::3], stream[2::3]))


def sub(a, b):
    return tuple(x-y for x, y in zip(a,b))


def cross(a, b):
    x,y,z = a
    u,v,w = b
    return y*w-z*v, z*u-x*w, x*v-y*u


def mix(a, b, t):
    return tuple(x+(y-x)*t for x,y in zip(a,b))


def hit(tri, point, axis):
    """Intersect an axis-parallel line with an original triangle."""
    i,j = [i for i in range(3) if i != axis]
    a,b,c = tri
    u,v = sub(b,a),sub(c,a)
    x,y = point[0]-a[i],point[1]-a[j]
    d = u[i]*v[j]-u[j]*v[i]
    if abs(d) < 1e-10:
        return None
    s,t = (x*v[j]-y*v[i])/d, (u[i]*y-u[j]*x)/d
    if min(s,t,1-s-t) >= -1e-6:
        return a[axis]+s*u[axis]+t*v[axis]
    return None


class Mesh:
    def __init__(self):
        self.pos, self.norm, self.uv = [], [], []

    def tri(self, a, b, c, uv, facing):
        n = cross(sub(b,a), sub(c,a))
        length = math.hypot(*n)
        assert length > 1e-8, (a,b,c)
        if sum(x*y for x,y in zip(n, facing)) < 0:
            b,c = c,b
            n = tuple(-x for x in n)
        n = tuple(x/length for x in n)
        tc = [uv(p,n) for p in (a,b,c)]
        d,e = sub(tc[1],tc[0]),sub(tc[2],tc[0])
        assert abs(d[0]*e[1]-d[1]*e[0]) > 1e-9, (a,b,c,tc)
        self.pos.extend((a,b,c))
        self.norm.extend([n]*3)
        self.uv.extend(tc)

    def solid(self, back, rim, front, uv):
        """Closed bevelled convex solid; each point ring has matching order."""
        center = tuple(sum(p[i] for p in back+front)/len(back+front) for i in range(3))

        def face(poly):
            outward = sub(tuple(sum(p[i] for p in poly)/len(poly) for i in range(3)),center)
            for i in range(1,len(poly)-1):
                self.tri(poly[0],poly[i],poly[i+1],uv,outward)

        face(back)
        face(front)
        for row,next_row in ((back,rim),(rim,front)):
            for i in range(len(row)):
                j = (i+1)%len(row)
                face([row[i],row[j],next_row[j],next_row[i]])

    def write(self, name, budget):
        count = len(self.pos)//3
        assert 0 < count <= budget
        edges = Counter()
        for i in range(0,len(self.pos),3):
            a,b,c = self.pos[i:i+3]
            for e in ((a,b),(b,c),(c,a)):
                edges[tuple(sorted(e))] += 1
        assert set(edges.values()) == {2}, f'{name}: open or non-manifold edge'
        blob,views,accessors = b'',[],[]
        for data,kind in ((self.pos,'VEC3'),(self.norm,'VEC3'),(self.uv,'VEC2')):
            packed = b''.join(struct.pack('<'+'f'*len(p),*p) for p in data)
            views.append(dict(buffer=0,byteOffset=len(blob),byteLength=len(packed),target=34962))
            fields = list(zip(*data))
            accessors.append(dict(bufferView=len(views)-1,componentType=5126,count=len(data),
                                  type=kind,min=[min(x) for x in fields],max=[max(x) for x in fields]))
            blob += packed
        gltf = dict(asset=dict(version='2.0'),scene=0,scenes=[dict(nodes=[0])],nodes=[dict(mesh=0,name=name)],
                    meshes=[dict(name=name,primitives=[dict(attributes=dict(POSITION=0,NORMAL=1,TEXCOORD_0=2))])],
                    buffers=[dict(byteLength=len(blob))],
                    bufferViews=views,accessors=accessors)
        j = json.dumps(gltf,separators=(',',':')).encode()
        j += b' '*(-len(j)%4)
        data = struct.pack('<4s4I',b'glTF',2,28+len(j)+len(blob),len(j),0x4E4F534A) + j
        data += struct.pack('<II',len(blob),0x004E4942) + blob
        (OUT/f'{name}.glb').write_bytes(data)
        return {'triangles':count, 'bounds_m':[accessors[0]['min'],accessors[0]['max']], 'sha256':sha256(data).hexdigest()}


def chapel():
    source = read_triangles(SOURCE/'landmarks.glb', 0, 'landmarks_0')
    receiver = [t for t in source if all(abs(p[0]-ORIGIN[0])<1e-5 and abs(p[2]-ORIGIN[2])<1.16
                                         and .449<p[1]<3.89 for p in t)]
    assert len(receiver) == 44, 'Chapel outer-face topology changed'
    rng = random.Random(237)
    m = Mesh()
    for side in (-1,1):
        inner = [(side*.925,h) for h in (0,.39,.86,1.26,1.74,2.20)]
        outer = [(side*1.135,h) for _,h in inner]
        # Follow the measured source's ten linear spans, not a smoothed curve
        # which would alternately float over, or disappear into, the old arris.
        for k in range(1,11):
            t = k/10
            for arr,w,p in ((inner,.925,3.22),(outer,1.135,3.43)):
                arr.append((side*w*(1-t*t), 2.2+(p-2.2)*(1.44*t-.44*t*t)))
        for k in range(len(inner)-1):
            a,b = inner[k:k+2]
            c,d = outer[k:k+2]
            # Discontinuous stones and individually dressed/chipped front bevels.
            # Gap measured along the inner edge. Never extend into the walkable opening.
            gap = .0038/math.dist(a,b)
            left,right = mix(a,b,gap),mix(a,b,1-gap)
            out_l,out_r = mix(c,d,gap),mix(c,d,1-gap)
            width = rng.uniform(.23,.35)
            corners = [mix(left,out_l,.024),mix(right,out_r,.024),mix(right,out_r,width),mix(left,out_l,width)]
            uc,vc = [sum(p[i] for p in corners)/4 for i in (0,1)]
            for u,v in corners + [(uc,vc)]:
                assert any(hit(t,(v+ORIGIN[1],u+ORIGIN[2]),0) is not None for t in receiver), (u,v)
            flat = [mix(p,(uc,vc),rng.uniform(.16,.31)) for p in corners]
            height = rng.uniform(.013,.025)
            u0,v0 = rng.random(),rng.random()

            def uv(p,n):
                # Narrow returns use depth as the second physical dimension.
                axis = max(range(3),key=lambda j:abs(n[j]))
                x,y,z = p
                u,v = ((z,-y),(z,x),(x,-y))[axis]
                return u/1.15+u0, v/1.15+v0

            ring = lambda x, points: [(x,h,w) for w,h in points]
            m.solid(ring(.003,corners),ring(-height*.46,corners),ring(-height,flat),uv)
    return m


def gatehouse():
    path = SOURCE/'doors/Doors.glb'
    oak = read_triangles(path,0,'AW_Door_Gatehouse_Oak')
    iron = read_triangles(path,0,'AW_Door_Gatehouse_Iron')
    cap = {tuple(p[:2]) for t in oak for p in t if abs(p[2]+.045)<1e-6}
    top = sorted((x,y) for x,y in cap if y>0)
    assert len(top) == 17 and abs(max(y for x,y in top)-2.6)<1e-5

    def height(x):
        (a,b),(c,d) = next((l,r) for l,r in zip(top,top[1:]) if l[0] <= x <= r[0])
        return b+(d-b)*(x-a)/(c-a)

    m = Mesh()
    rng = random.Random(599)
    edges = [.008,.213,.413,.667,.899,1.122,1.357,1.592]
    strip = [.064,.243,.429,.629,.82,.137,.527]
    for side in (-1,1):
        for i,(l,r) in enumerate(zip(edges,edges[1:])):
            l,r = l+.0018,r-.0018
            xs = [l]+[x for x,y in top if l<x<r]+[r]
            bottom = rng.uniform(.007,.013)
            inset = rng.uniform(.008,.014)
            roof = [(x,height(x)-inset) for x in xs]
            mid = ((l+r)*.5,1.1)
            points = [(l,bottom+.004),(l+.005,bottom),(r-.006,bottom),(r,bottom+.007)]+roof[::-1]
            flat = [(x+(mid[0]-x)*.023,y+(mid[1]-y)*.004) for x,y in points]
            thick = rng.uniform(.0046,.0084)
            offset = rng.random()
            s = strip[(i+(3 if side>0 else 0))%len(strip)]

            def uv(p,n):
                x,y,z = p
                axis = max(range(3),key=lambda j:abs(n[j]))
                if axis == 0:  # side grain still vertical
                    return s+(z-side*.045)*.25, offset-y*.47
                if axis == 1:
                    return s+(x-mid[0])*.22, offset+z*.47
                return s+side*(x-mid[0])*.22, offset-y*.47

            ring = lambda z, xy: [(x,y,side*z) for x,y in xy]
            m.solid(ring(.044,points),ring(.045+thick*.40,points),ring(.045+thick,flat),uv)

    pins = Mesh()
    for y in (.45,1.75):
        for x in (.21,.53,.93):
            f = min(z for t in iron if (z:=hit(t,(x,y),2)) is not None)
            assert -.070 < f < -.051, (x,y,f)
            r = rng.uniform(.011,.0145)
            phase = rng.random()
            outline = [(math.cos(phase+i*math.tau/7)*r,math.sin(phase+i*math.tau/7)*r) for i in range(7)]
            ring = lambda z, s: [(x+a*s,y+b*s,z) for a,b in outline]

            def uv(p,n):
                axis = max(range(3),key=lambda j:abs(n[j]))
                u,v = ((p[2],-p[1]),(p[0],p[2]),(p[0],-p[1]))[axis]
                return u*2.7+.17, v*2.7+.42

            pins.solid(ring(f+.002,1),ring(f-.002,1),ring(f-.007,.62),uv)
    return m,pins


def main():
    OUT.mkdir(parents=True,exist_ok=True)
    stone = chapel()
    wood,pins = gatehouse()
    manifest = {name:mesh.write(name,budget) for name,mesh,budget in (
        ('SM_AW_Craft_ChapelArris',stone,900),('SM_AW_Craft_GatehouseOak',wood,800),('SM_AW_Craft_GatehousePins',pins,260))}
    (OUT/'mesh_manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    print(json.dumps(manifest,indent=2))


if __name__ == '__main__':
    main()
