"""Convert the original Ion Equipment streams into a named Fieldwork part library."""
from pathlib import Path
import json,struct,sys
src=Path(sys.argv[1])/'Assets/MiniGames/Ultimatron/Resources'
data=bytearray()
views=[];accessors=[];nodes=[];materials=[];meshes=[]
def stream(fmt,values,typ,kind=5126):
    start=len(data)
    for v in values:data.extend(struct.pack(fmt,*v))
    views.append(dict(buffer=0,byteOffset=start,byteLength=len(data)-start))
    accessor=dict(bufferView=len(views)-1,componentType=kind,count=len(values),type=typ)
    if typ=='VEC3':accessor.update(min=list(map(min,zip(*values))),max=list(map(max,zip(*values))))
    accessors.append(accessor)
    return len(accessors)-1
for part in ['Bike','Disc']:
    with (src/('Ion'+part+'.bytes')).open('rb') as f:
        n,sections=struct.unpack('<ii',f.read(8))
        v=list(struct.iter_unpack('<3f3h2fBB',f.read(28*n)))
        for j in range(sections):
            size=struct.unpack('<i',f.read(4))[0]
            order={};indices=[]
            for a,b,c in struct.iter_unpack('<III',f.read(4*size)):
                for i in (a,c,b):indices.append((order.setdefault(i,len(order)),))
            xyz=stream('<3f',[(-v[i][0],v[i][1],v[i][2]) for i in order],'VEC3')
            normal=stream('<3f',[(-v[i][3]/32767,v[i][4]/32767,v[i][5]/32767) for i in order],'VEC3')
            ix=stream('<I',indices,'SCALAR',5125)
            name=part.lower()+str(j)
            nodes.append(dict(name=name,mesh=len(meshes)))
            materials.append(dict(name=name,pbrMetallicRoughness=dict(metallicFactor=.3,roughnessFactor=.36)))
            meshes.append(dict(name=name,primitives=[dict(attributes=dict(POSITION=xyz,NORMAL=normal),indices=ix,material=len(materials)-1)]))
manifest=dict(asset=dict(version='2.0'),scene=0,scenes=[dict(nodes=list(range(len(nodes))))],nodes=nodes,meshes=meshes,accessors=accessors,bufferViews=views,buffers=[dict(byteLength=len(data))],materials=materials)
raw=json.dumps(manifest).encode()
raw+=b' '*(-len(raw)%4)
(Path(__file__).parent/'assets/ion.glb').write_bytes(struct.pack('<4sIII4s',b'glTF',2,28+len(raw)+len(data),len(raw),b'JSON')+raw+struct.pack('<I4s',len(data),b'BIN\0')+data)
