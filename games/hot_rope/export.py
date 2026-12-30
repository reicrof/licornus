"""Import the source courtyard, all six WAV cues and a short tucked jump."""
from pathlib import Path
import sys
import ufbx
import re

folder=Path(__file__).resolve().parent
sys.path.insert(0,str(folder.parents[1]/'tools'))
from gamejam import import_media
from parts import Library, Assembly, cylinder
from unity_scene import Scene, objects, primitive
from fbx_parts import add_uv_mesh
from animations import export

project=Path(sys.argv[1])
root=project/'Assets/MiniGames/HotRope'
pack=project/'Assets/Synty/PolygonGeneric'
texture=pack/'Textures/Generic_Rock.png'
kit=Library()
import_media(folder,project)
court=Scene(root/'Prefabs/Courtyard.prefab')
materials={}
for name in ('Moonlit stone','Silver stone','Iron','Brass'):
    path=root/'Materials'/(name+'.mat')
    guid=re.search('guid: (\\w+)',Path(str(path)+'.meta').read_text())[1]
    data=next(objects(path,{'Material'}))[2]['m_SavedProperties']
    tint=next(item['_BaseColor'] for item in data['m_Colors'] if '_BaseColor' in item)
    rgb=sum(round(tint[k]*255)<<bit for bit,k in zip((16,8,0),'rgb'))
    fields={k:v for row in data['m_Floats'] for k,v in row.items()}
    materials[guid]=(rgb,fields['_Metallic'],1-fields['_Smoothness'],name.endswith('stone'))

stage,post=Assembly(),Assembly()
stage.box((0,-1,0),(130,.08,130),(0x03060c,0,1,False))
pillars=[]
for tag,mesh,mats in court.meshes():
    name=court.names[tag]
    (x,y,z),q,size=court.pose(tag)
    if name=='Synty courtyard pillar':
        pillars.append((x,-z))
        continue
    target=post if name in ('Rope turning tower','Brass axle') else stage
    if target==post:
        if x<0:
            continue
        x=0
    key=materials[mats[0]['guid']]
    primitive(target,mesh['fileID'],(x,y,-z),size,key,q)
for model,name in ((post,'tower'),(stage,'courtyard')):
    for (color,metal,rough,mapped),(points,normals,tris) in model.groups.items():
        uv=[(0,0),(1,0),(1,1),(0,1)]*(len(points)//4)
        kit.add(name,points,normals,tris,color,metal,rough,uv,texture if mapped else None)
source=ufbx.load_file(str(pack/'Models/Base/SM_Bld_Base_Pillar_01.fbx'))
nodes=list(source.nodes)
mesh=next(n.mesh for n in nodes if n.mesh)
points=[(-.006*x,.008*y,-.006*z) for x,y,z in mesh.vertices]
add_uv_mesh(kit,'pillar',mesh,points,texture)
cylinder(kit,'ring',40)
kit.save(folder/'assets/court.glb')
print('Pillars',sorted(pillars))
export(folder.parents[1],game=folder.name)
