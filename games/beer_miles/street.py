"""Export the original Back Bay FBX and pint inside background Blender."""
from pathlib import Path
import sys
folder = Path(__file__).resolve().parent
sys.path.insert(0,str(folder.parents[1]/'tools'))
from parts import Library
from blender_parts import read_scene, add_scene

root = Path(sys.argv[-1])/'Assets/MiniGames/BeerMiles'
lib = Library()
objects = read_scene(root/'Resources/BackBay/BeerMiles-BackBay.fbx')
# The pavement and curb share a vertical plane at +/-11.5. Recess the
# concealed edge and separate the expansion strips from the pavement.
for obj in objects:
    if not obj.name.startswith('Sidewalk_'):
        continue
    world = obj.matrix_world
    local = world.inverted()
    for vertex in obj.data.vertices:
        p = world @ vertex.co
        if abs(abs(p.x)-11.5) < .001 and (abs(p.z-.16) < .001 or abs(p.z+.12) < .001):
            p.x *= 11.60/11.5
        if abs(p.z-.163) < .0005:
            p.z = .171
        vertex.co = local @ p
names = add_scene(lib,objects,'street')
assert names == ['street','street2'], names
# Decompose Sugamo's original OBJ into a gripped handle, rising foam and a
# column scaled about its base. Keep only edge bands of the transparent shell.
points, normals, batches = [], [], {}
for line in next((root/'Model').rglob('model.obj')).read_text().splitlines():
    fields = line.split()
    if not fields:
        continue
    kind = fields[0]
    if kind == 'o':
        group = fields[1]
    elif kind == 'usemtl':
        material = fields[1]
    elif kind == 'v':
        points.append(tuple(float(x) for x in fields[1:]))
    elif kind == 'vn':
        normals.append(tuple(float(x) for x in fields[1:]))
    elif kind == 'f':
        part = {'mat12':'lager','mat21':'foam','mat24':'stein'}[material]
        src = [tuple(map(int, x.split('/'))) for x in fields[1:]]
        if group == 'group1089337075':
            if max(points[i-1][1] for i,_,_ in src) > -.12:
                continue
        verts, norms, faces = batches.setdefault(part,([],[],[]))
        start = len(verts)
        for i,_,j in src:
            x,y,z = points[i-1]
            verts.append((x-.005,y+.138,z+.07))
            norms.append(normals[j-1])
        for k in range(2,len(src)):
            faces.append((start,start+k-1,start+k))
for name,(v,n,t) in batches.items():
    lib.add(name,v,n,t,{'stein':0xb5d2db,'lager':0xffbb1a,'foam':0xfff9ed}[name],.12,.21)
lib.save(folder/'assets/back_bay.glb')
