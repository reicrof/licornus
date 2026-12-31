"""Export the original garden, gold sweep, team regalia and three local clips."""
import math
from pathlib import Path
import sys

folder = Path(__file__).resolve().parent
sys.path.insert(0,str(folder.parents[1]/'tools'))
from parts import Assembly, Library, cylinder
from gamejam import import_media
from motion import rotation
from unity_scene import Scene, objects, primitive
from animations import export
from sky import sky

project = Path(sys.argv[1])
root = project/'Assets/MiniGames/MidasTouch'
kit = Library()
gold = 0xe8d6a0


def scene():
    # The scene is completely expanded. Preserve the actual randomized foliage.
    import re
    materials = {}
    for path in sorted((root/'Materials').glob('*.mat')):
        if path.stem == 'Polished Gold':
            continue
        guid = re.search('guid: (\\w+)',Path(str(path)+'.meta').read_text())[1]
        doc = next(objects(path,{'Material'}))[2]['m_SavedProperties']
        color = next(row['_BaseColor'] for row in doc['m_Colors'] if '_BaseColor' in row)
        smooth = next(row['_Smoothness'] for row in doc['m_Floats'] if '_Smoothness' in row)
        rgb = sum(round(color[k]*255) << bit for k,bit in zip('rgb',(16,8,0)))
        materials[guid] = rgb,1-smooth
    # Seen beyond the garden when looking straight down at the border.
    model_floor=Assembly()
    model_floor.box((0,-26,0),(460,.1,460),0x08130c)
    model_floor.save(kit,'garden')
    garden = Scene(root/'Scenes/MidasTouch.unity')
    model = Assembly()
    for tag,mesh,mats in garden.meshes():
        pos,q,scale = garden.pose(tag)
        pos = pos[0],pos[1],-pos[2]
        q = -q[0],-q[1],q[2],q[3]
        primitive(model,mesh['fileID'],pos,scale,materials[mats[0]['guid']],q,16)
    for (color,rough),(points,normals,triangles) in model.groups.items():
        kit.add('garden',points,normals,triangles,color,rough=rough)


def regalia():
    crown = Assembly()
    crown.drum((0,0,0),.325,.26,gold)
    for i in range(5):
        a=i*math.tau/5
        crown.ball((math.cos(a)*.25,.22,math.sin(a)*.25),(.16,.38,.16),gold)
    crown.save(kit,'crown',metal=.78,rough=.19)
    wings = Assembly()
    for side in (-1,1):
        primitive(wings,10207,(.62*side,0,-.10),(.9,.1,.45),0xd9f2f0,rotation(0,-25*side,15*side))
    wings.save(kit,'wings',rough=.18)
    cylinder(kit,'marker',32)


def treasure(name,coat,color,components):
    model=Assembly()
    # Move each component's outer surface through the original surface. The
    # intersection of the two is a horizontal waterline at the animated height.
    # Using the same delta at coincident cap/side vertices keeps seams closed.
    deltas=[]
    for shape,pos,size,*angles in components:
        kind={'ball':10207,'tube':10206,'capsule':10208}[shape]
        first=len(deltas)
        primitive(model,kind,pos,size,color,rotation(*angles),32)
        for point in model.groups[color][0][first:]:
            deltas.append(tuple((v-c)*.075 for v,c in zip(point,pos)))
    points,normals,triangles = model.groups[color]
    height=max(v[1] for v in points)+.08
    shell=[tuple(v-d*p[1]/height for v,d in zip(p,delta)) for p,delta in zip(points,deltas)]
    kit.add(name,points,normals,triangles,color,rough=.54)
    kit.add(coat,shell,normals,triangles,gold,metal=.75,rough=.21)
    kit.shape_keys(coat,{'rise':deltas})


import_media(folder,project)
scene()
sky(kit,root/'Lighting/Sun.png')
regalia()
treasure('mushroom','m_gold',0xad3b21,[
    ('capsule',(0,.45,0),(.45,.45,.45)), ('ball',(0,.92,0),(1.45,.55,1.45))])
treasure('acorn','a_gold',0x6b401c,[
    ('ball',(0,.62,0),(.95,1.25,.95)), ('ball',(0,1.04,0),(1.12,.4,1.12)),
    ('capsule',(.08,1.28,0),(.16,.23,.16))])
treasure('pebble','p_gold',0x667a78,[('ball',(0,.47,0),(1.3,.92,1.05),-12,-25,8)])
treasure('urn','u_gold',0xa35c3d,[
    ('tube',(0,.53,0),(.85,.5,.85)), ('tube',(0,1.04,0),(1.1,.09,1.1)),
    ('tube',(0,.09,0),(1,.09,1))])
treasure('pear','f_gold',0x99b030,[
    ('ball',(0,.48,0),(1.15,.95,1.15)), ('ball',(0,.96,0),(.67,.75,.67)),
    ('capsule',(0,1.37,0),(.12,.21,.12))])
treasure('relic','r_gold',0xa3abb3,[
    ('tube',(0,.12,0),(1.25,.12,1.25)), ('tube',(0,.6,0),(.32,.5,.32)),
    ('ball',(0,1.18,0),(1.45,.85,1.45)), ('tube',(0,1.5,0),(1.6,.08,1.6)),
    *[('ball',(.83*d,1.16,0),(.4,.68,.3)) for d in (-1,1)]])
kit.save(folder/'assets/garden.glb')
export(folder.parents[1],game=folder.name)
