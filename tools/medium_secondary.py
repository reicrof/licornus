"""Prepare local size targets and helper weights on the complete fitted medium.

The source GLB stays unchanged. The demo uses its textures/rig and replaces
only the interleaved vertex stream with these same-topology surfaces.
"""
from copy import deepcopy
from functools import lru_cache
import json
import math
from pathlib import Path
import struct

from secondary_mesh import Vertex, VERTEX, skin_weights, surface_normals, write_part


def smooth(a, b, x):
    t = max(0, min(1, (x-a)/(b-a)))
    return t*t*(3-2*t)


def attachment(p):
    x,y,z = p
    return (smooth(.075,.12,z) * smooth(1.02,1.08,y)
            * (1-smooth(1.15,1.20,y)) * (1-smooth(.12,.18,abs(x))))


def velocity(p):
    anchor = (.075*math.tanh(p[0]/.025), 1.145, .055)
    return tuple(attachment(p)*(v-a) for v,a in zip(p,anchor))


@lru_cache(maxsize=None)
def target(p, size):
    if size == 1 or not attachment(p):
        return p
    # Integrating a smooth local scale field preserves the surrounding torso
    # and shrinks the cup in all three dimensions without an attachment crease.
    step = math.log(.55 if size == .3 else .78)/20
    def add(a,b,t):
        return tuple(x+t*y for x,y in zip(a,b))
    for _ in range(20):
        a=velocity(p); b=velocity(add(p,a,step/2))
        c=velocity(add(p,b,step/2)); d=velocity(add(p,c,step))
        p=tuple(v+step*(aa+2*bb+2*cc+dd)/6 for v,aa,bb,cc,dd in zip(p,a,b,c,d))
    return p


def main():
    source=Path('assets/characters/medium-fit.glb')
    out=source.with_suffix('.part')
    raw=source.read_bytes();n=struct.unpack_from('<I',raw,12)[0]
    doc=json.loads(raw[20:20+n]);binary=raw[28+n:]
    primitive=doc['meshes'][0]['primitives'][0]
    pos=doc['accessors'][primitive['attributes']['POSITION']]
    view=doc['bufferViews'][pos['bufferView']]
    assert view['byteStride']==52 and not pos.get('byteOffset',0)
    vertices=[]
    for i in range(pos['count']):
        row=VERTEX.unpack_from(binary,view['byteOffset']+52*i)
        vertices.append(Vertex(row[:3],row[3:6],row[6:8],
                               {j:w for j,w in zip(row[8:12],row[12:]) if w}))
    index=doc['accessors'][primitive['indices']];iv=doc['bufferViews'][index['bufferView']]
    start=iv['byteOffset']+index.get('byteOffset',0)
    triangles=list(struct.iter_unpack('<3I',binary[start:start+4*index['count']]))
    original=deepcopy(vertices)
    nodes=doc['nodes'];joints=doc['skins'][0]['joints']
    parents={c:i for i,node in enumerate(nodes) for c in node.get('children',[])}
    @lru_cache(maxsize=None)
    def world(i):
        p=nodes[i].get('translation',(0,0,0))
        return tuple(a+b for a,b in zip(p,world(parents[i]))) if i in parents else tuple(p)
    chest=next(j for j,i in enumerate(joints) if nodes[i].get('name')=='Chest')
    helpers=[(j,world(i)) for j,i in enumerate(joints)
             if nodes[i].get('name','').startswith('Secondary.Chest.')
             and not nodes[i]['name'].endswith('.0')]
    assert len(helpers)==6
    for v in vertices:
        mask=attachment(v.position)
        if not mask:
            continue
        base={j:w*(1-mask) for j,w in v.skin.items()}
        base[chest]=base.get(chest,0)+mask
        amount=.90*mask
        closest=sorted(((j,math.exp(-sum(((a-b)/s)**2 for a,b,s in
                          zip(v.position,p,(.085,.085,.13))))) for j,p in helpers),
                       key=lambda v:-v[1])[:3]
        total=sum(w for j,w in closest)
        skin={j:w*(1-amount) for j,w in base.items()}
        for j,w in closest:skin[j]=skin.get(j,0)+amount*w/total
        v.skin=skin_weights(skin)
    write_part(out,vertices,triangles)
    samples={}
    for size in (.3,.6,1):
        shape=deepcopy(original)
        for v in shape:v.position=target(v.position,size)
        selected=[v.position!=base.position for v,base in zip(shape,original)]
        moved=set(i for i,v in enumerate(selected) if v)
        selected=set(moved)
        for tri in triangles:
            if any(i in moved for i in tri):selected.update(tri)
        if size!=1:
            surface_normals(shape,triangles,[i in selected for i in range(len(shape))],original)
        samples[size]=shape
    for size,lo,hi in ((.45,.3,.6),(.8,.6,1)):
        shape=deepcopy(original)
        for v,a,b in zip(shape,samples[lo],samples[hi]):
            v.position=tuple((x+y)/2 for x,y in zip(a.position,b.position))
            normal=tuple((x+y)/2 for x,y in zip(a.normal,b.normal))
            length=math.sqrt(sum(x*x for x in normal))
            v.normal=a.normal if a.normal==b.normal else tuple(x/length for x in normal)
        samples[size]=shape
    keys=(.3,.45,.6,.8,1)
    records=bytearray();count=0
    helper_set={j for j,p in helpers}
    for i,v in enumerate(vertices):
        if all(s[i].position==v.position and s[i].normal==v.normal for s in samples.values()):
            continue
        influence=sum(w for j,w in v.skin.items() if j in helper_set)
        records+=struct.pack('<I34f',i,influence,0,0,0,
                             *(x for k in keys for x in (*samples[k][i].position,*samples[k][i].normal)))
        count+=1
    checksum=2166136261
    for v in out.read_bytes():checksum=((checksum^v)*16777619)&0xffffffff
    out.with_suffix('.sizes').write_bytes(struct.pack('<4sIIII5f',b'SSZ2',len(vertices),count,checksum,1,*keys)+records)
    profiles=[]
    for size,width,upper,lower in ((.3,.065,.065,.050),(.6,.077,.075,.063),(1,.090,.085,.075)):
        x,y,z=target((.075,1.12,.160),size)
        profiles.append((size,x,y,width,upper,lower,z-.075))
    rows=["    {"+", ".join(f'{v:.8f}f' for v in p)+"}" for p in profiles]
    Path('src/secondary_medium_profile.inc').write_text(
        '// Generated by tools/medium_secondary.py from medium-fit.glb.\n'
        'static const float breast_chest_targets[3][7] = {\n'+',\n'.join(rows)+'\n};\n')
    print(f'Prepared complete medium: {len(vertices)} vertices, {len(triangles)} triangles, {count} size records')


if __name__=='__main__':main()
