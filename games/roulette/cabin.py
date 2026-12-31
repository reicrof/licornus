"""Run with Blender in background mode. Distances follow the supplied cabin prefab."""
import sys
from math import cos, sin, tau
from pathlib import Path

folder = Path(__file__).resolve().parent
sys.path.insert(0,str(folder.parents[1]/'tools'))
from blender_parts import read_scene, add_scene
from parts import Library, Assembly, unity_mesh

jam = Path(sys.argv[-1])/'Assets'
lib = Library()
steel, dark, wood, snow, brass = 0x536176, 0x392326, 0x643a28, 0xc4def4, 0x9e6121
wall = Assembly()
for row in range(12):
    y = .22 + row*.42
    for x in ([-4.75,4.75] if 1.3 < y < 3.5 else [0]):
        wall.drum((7,y,x),.23,4.5 if x else 14,wood,True)
for x in (-2.5,0,2.5):
    wall.box((6.84,2.42,x),(.22,2.5,.13),dark)
for y in (1.2,2.45,3.65):
    wall.box((6.8,y,0),(.3,.14,5.3),dark)
wall.box((7.3,1.3,0),(.55,.13,5.1),snow)
wall.save(lib,'wall')

room=Assembly()
for i in range(28):
    room.box((i*.5-6.75,-.1,0),(.48,.2,14),wood)
room.box((0,5.4,0),(14,.2,14),wood)
for x in range(-6,7,3):
    room.box((x,5.15,0),(.28,.35,14),dark)
for radius, y, height, color in [(3.2,.82,.26,dark),(3.14,.95,.09,0x9b6038),(.6,.4,.8,dark)]:
    room.drum((0,y,0),radius,height,color,sides=96)
for side in [-2.1,2.1]:
    room.drum((side,4.6,0),.0125,1.1,steel)
    room.drum((side,4.05,0),.35,.3,brass)
    room.ball((side,3.92,0),(.23,.23,.23),0xffcb6c)
# Project the supplied plank pattern over the tabletop.
points, normals, faces = room.groups.pop(0x9b6038)
room.save(lib,'lodge')
lib.add('lodge',points,normals,faces,0xd9b5a0,
        uv=[(.5+x/6.3,.5+z/6.3) for x,y,z in points],
        png=jam/'Synty/PolygonGeneric/Textures/Generic_Wood.png')
outside=Assembly()
outside.box((0,-.27,0),(70,.2,70),snow)
for i in range(24):
    a=i*tau/24
    radius=11+i%3*2
    outside.ball((sin(a)*radius,-.15,cos(a)*radius),(3.5,.6,3.5),snow,10)
outside.ball((0,0,0),(115,115,115),0x162131,32,invert=True)
outside.save(lib,'forest')
trees=read_scene(jam/'Synty/PolygonGeneric/Models/SM_Gen_Env_Tree_Pine_01.fbx')
add_scene(lib,trees,'tree')
chair=Assembly()
chair.box((0,.62,0),(.85,.14,.85),dark)
chair.box((0,1.1,-.4),(.85,.85,.12),wood)
for x in (-.32,.32):
    for z in (-.32,.32):
        chair.box((x,.3,z),(.12,.6,.12),dark)
chair.save(lib,'chair')
vertices, triangles=unity_mesh(jam/'MiniGames/Roulette/Prefabs/RevolverMesh.asset')
scale=.72/(max(v[0] for v in vertices)-min(v[0] for v in vertices))
points=[(z*scale,(y-8)*scale,-(x+4)*scale) for x,y,z,*_ in vertices]
normals=[(c,b,-a) for x,y,z,a,b,c in vertices]
for faces, color, metal in [(triangles[:3371],steel,.8),(triangles[3371:],dark,0)]:
    lib.add('gun',points,normals,[(a,c,b) for a,b,c in faces],color,metal,.36)
bottle=Assembly()
bottle.drum((0,0,0),.063,.245,0x144a2e)
bottle.drum((0,.165,0),.027,.135,0x144a2e)
bottle.drum((0,0,0),.064,.125,0xe9d7a6)
bottle.box((0,0,.064),(.053,.06,.007),0xb23022)
bottle.drum((0,.23,0),.03,.018,brass)
bottle.save(lib,'bottle',rough=.23)
glass=Assembly()
glass.drum((0,0,0),.045,.128,0xe4eef0)
glass.drum((0,.066,0),.041,.006,0xa8d8e9)
glass.save(lib,'glass',rough=.14)
stain=Assembly()
stain.drum((0,0,0),1,.015,0x691719)
for i in range(9):
    stain.drum((1.25*sin(43*i),0,1.2*cos(47*i)),.1+.03*i,.016,0x861e16,sides=8)
stain.save(lib,'stain')
lib.save(folder/'assets/cabin.glb')
