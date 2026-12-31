"""Bake the Unity arena, original vehicle prefabs and collision layout.
Run with PyYAML and ufbx 0.0.13. No Unity editor or .NET runtime needed.
"""
from collections import defaultdict
from functools import lru_cache
from math import atan2,cos,sin,tau,radians
from pathlib import Path
import shutil
import subprocess
import sys
import ufbx

folder = Path(__file__).resolve().parent
sys.path.insert(0,str(folder.parents[1]/'tools'))
from parts import Library, Assembly, cylinder, unity_mesh
from fbx_parts import triangle_normal
from unity_scene import Scene, objects, references
from motion import rotate, sub
from gamejam import import_media

project = Path(sys.argv[1])
assets = project/'Assets'
t = assets/'MiniGames/TankRumble'
world = t/'Scenes/TankRumble.unity'
board = t/'Prefabs/TankRumbleBoard.prefab'
refs = references(assets, [world,*sorted((t/'Prefabs').rglob('*.prefab'))])
library = Library()
# Keep the ufbx owners alive while cached mesh properties are being read.
sources = []
batches = defaultdict(lambda: ([],[],[],[]))


def mirror(v):
    return -v[0],v[1],v[2]


@lru_cache(None)
def model(path):
    source = ufbx.load_file(str(path))
    nodes = list(source.nodes)
    sources.append((source,nodes))
    data = {}
    for node in nodes:
        mesh = node.mesh
        if not mesh:
            continue
        sources.append(mesh)
        mats = sorted(set(mesh.face_material))
        uv = mesh.vertex_uv
        xyz = [tuple(x*source.settings.unit_meters for x in p) for p in mesh.vertices]
        groups = [[] for _ in mats]
        for index,face in enumerate(mesh.faces):
            slot = mats.index(mesh.face_material[index])
            for i in range(1,face.num_indices-1):
                triangle = []
                for k in (0,i,i+1):
                    j = face.index_begin+k
                    point = xyz[mesh.vertex_indices[j]]
                    tex = uv.values[uv.indices[j]]
                    triangle.append((point,(tex.x,1-tex.y)))
                groups[slot].append(triangle)
        data[node.name] = groups
    # Unity names the root mesh after the FBX, not its internal node.
    if path.stem not in data:
        data[path.stem] = next(iter(data.values()))
    return data


@lru_cache(None)
def material(name):
    if 'Nature' in name:
        return 0xffffff,assets/'SimpleNaturePack/Textures/NaturePackLite_Texture_01.png'
    burnt = name.startswith('Charred_')
    name = name.removeprefix('Charred_')
    if name.startswith('light'):
        return (0x332f2d if burnt else 0x04edff if name=='light-1' else 0xffa000),None
    group,idx=name.split('-')
    return (0x423d3a if burnt else 0xffffff),assets/f'LowPolyScifiVehicles/Art/Texture/{group}-color-{idx} copy.png'


def collect(scene,tag,mesh,mats,part,origin=(0,0,0),root=0):
    file = refs[mesh['guid']]
    pose = scene.pose(tag,root)
    if file.suffix == '.asset':
        vertices,triangles = unity_mesh(file)
        points,normals,uv,faces = batches[part,'Dirt']
        first = len(points)
        points.extend(mirror(scene.point(p[:3],pose)) for p in vertices)
        normals.extend([(0,1,0)]*len(vertices))
        for a,b,c in triangles:
            normal = triangle_normal(*(points[first+i] for i in (a,b,c)))
            faces.append(tuple(first+i for i in ((a,b,c) if normal[1]>0 else (a,c,b))))
        return
    groups = model(file)[scene.names[tag]]
    assert len(groups)==len(mats),(tag,file,len(groups),len(mats))
    cache = {}
    for group,mat in zip(groups,mats):
        key = refs[mat['guid']].stem
        points,normals,uv,faces = batches[part,key]
        unique={}
        for triangle in group:
            coords=[]
            for raw,tex in triangle:
                if raw not in cache:
                    cache[raw] = mirror(sub(scene.point(mirror(raw),pose),origin))
                coords.append(cache[raw])
            normal = triangle_normal(*coords)
            indices=[]
            for point,(_,tex) in zip(coords,triangle):
                k=point,tex,tuple(round(n,4) for n in normal)
                if k not in unique:
                    unique[k]=len(points)
                    points.append(point)
                    normals.append(normal)
                    uv.append(tex)
                indices.append(unique[k])
            faces.append(tuple(indices))


placements = defaultdict(list)

def forest():
    scene = Scene(world)
    for tag,mesh,mats in scene.meshes():
        if mesh.get('guid') not in refs or scene.names[tag].endswith('_LOD1'):
            continue
        parents = list(scene.path(tag))
        names = [scene.names[x] for x in parents]
        if 'Walls' in names:
            # Reuse the two authored states in local space at each destructible.
            if 'Destructible log wall 0' in names:
                collect(scene,tag,mesh,mats,'logs' if 'Intact' in names else 'rubble',
                        root=parents[names.index('Destructible log wall 0')])
        elif 'Earth' in names:
            collect(scene,tag,mesh,mats,'dirt')
        else:
            # Preserve full-detail meshes once. These Unity objects have uniform scale
            # and a single yaw, even after resolving their parents.
            label=scene.names[tag]
            if label.startswith(('Tree_', 'Bush_', 'Rock_', 'Flowers_', 'Grass_', 'Mushroom_', 'Stump_', 'Ground_', 'Branch_')):
                at,(qx,qy,qz,qw),sc=scene.pose(tag)
                assert abs(qx)+abs(qz)<1e-6 and max(sc)-min(sc)<1e-5
                key=label.split('_LOD')[0].lower()
                if not placements[key]:
                    collect(scene,tag,mesh,mats,key,root=tag)
                placements[key].append((mirror(at),-2*atan2(qy,qw),sc[0]))
                continue
            collect(scene,tag,mesh,mats,'woods')


def vector(v):
    return '{'+','.join(f'{x:.7f}f' for x in v)+'}'


def vehicles(out):
    pivot = []
    wheels = [None]*4
    for i,name in enumerate(['Light','Medium','Heavy']):
        path = t/f'Prefabs/Tanks/TankRumble_{name}.prefab'
        scene = Scene(path)
        for tag in scene.names:
            label = scene.names[tag]
            if label=='TurretPivot':
                pivot.append(mirror(scene.pose(tag)[0]))
            elif label.startswith('WheelPivot'):
                wheels[int(label[-1])]=mirror(scene.pose(tag)[0])
        for tag,mesh,mats in scene.meshes():
            names=[scene.names[k] for k in scene.path(tag)]
            wheel=next((int(n[-1]) for n in names if n.startswith('WheelPivot')),None)
            if wheel is not None:
                collect(scene,tag,mesh,mats,'tire'+str(wheel),mirror(wheels[wheel]))
            elif 'TurretPivot' in names:
                collect(scene,tag,mesh,mats,'gun'+str(i),mirror(pivot[i]))
            else:
                collect(scene,tag,mesh,mats,'body'+str(i))
        wreck=Scene(path.with_name(path.stem+'_Destroyed.prefab'))
        for tag,mesh,mats in wreck.meshes():
            collect(wreck,tag,mesh,mats,'wreck'+str(i))
    for name,points in [('pivot',pivot),('wheel',wheels)]:
        out.write('static const LcVec '+name+'[] = {'+', '.join(map(vector,points))+'};\n')


def baked_layout(out):
    data = [o for _,_,o in objects(board,{'MonoBehaviour'})]
    rules = next(o['tuning'] for o in data if 'tuning' in o)
    art = next(o['art'] for o in data if 'art' in o)
    layout = rules['Arena']
    out.write('// Generated by export.py from TankRumbleBoard and the vehicle prefabs.\n#pragma once\n')
    out.write('static const Spec spec[3] = {\n')
    fields='MaxSpeed ReverseSpeed Acceleration Braking TurnRate TurretTurnRate Radius MaxHP FireInterval Damage ProjectileSpeed Range SplashDamage SplashRadius Spread MuzzleDistance CameraDistance CameraHeight'.split()
    for i,name in enumerate(['Light','Medium','Heavy']):
        out.write('    '+vector([rules[name][k] for k in fields]+[art['MuzzleHeights'][i]])+',\n')
    out.write('};\n')
    for kind in ['Spawns','Pads']:
        out.write('static const LcXZ '+kind.lower()+'[] = {\n')
        for p in layout[kind]:
            out.write('    '+vector((-p['x'],p['y']))+',\n')
        out.write('};\n')
    blocks=layout['Blocks']+layout['Walls']
    out.write('enum { SOLID = %d, WALLS = %d };\n' % (len(layout['Blocks']),len(layout['Walls'])))
    out.write('static const Block cover[SOLID+WALLS] = {\n')
    for b in blocks:
        c=b['Center']
        h=b['HalfSize']
        angle=-radians(b['Angle'])
        out.write('    {'+vector((-c['x'],c['y']))+', '+vector((h['x'],h['y']))+', '+
                  vector((sin(angle),cos(angle)))+', %.6ff},\n'%b['Height'])
    out.write('};\n')
    # Static broad phase, with enough margin for the largest tank.
    cellids=[]
    offsets=[]
    for j in range(34):
        for i in range(34):
            x,z=8*i-132,8*j-132
            offsets.append(len(cellids))
            for k,b in enumerate(blocks):
                radius=sum(b['HalfSize'].values())+4+2.45
                if abs(x+b['Center']['x'])<=radius and abs(z-b['Center']['y'])<=radius:
                    cellids.append(k)
    offsets.append(len(cellids))
    assert offsets[-1]<65536
    for name,entries in [('cells',offsets),('indexes',cellids)]:
        out.write('static const unsigned short '+name+'[] = {\n')
        for k in range(0,len(entries),20):
            out.write('    '+', '.join(map(str,entries[k:k+20]))+',\n')
        out.write('};\n')


def icons():
    dest=folder/'assets/images'
    for kind in ['Card_Light','Card_Medium','Card_Heavy','Powerup_Health','Powerup_Turbo',
                 'Powerup_Mines','Powerup_Missiles','Powerup_Shield']:
        shutil.copyfile(t/f'Textures/{kind}.png',dest/(kind.split('_')[1].lower()+'.png'))


def kit():
    woods = Library()
    library.add("dirt", [(-220,0,-220),(-220,0,220),(220,0,220),(220,0,-220)],
                [(0,1,0)]*4,[(0,1,2),(0,2,3)],0x689253)
    for (name,mat),(points,normals,uv,faces) in batches.items():
        color,tex=material(mat) if mat!='Dirt' else (0x82684d,None)
        batch = woods if name.startswith("woods") or name in placements else library
        batch.add(name,points,normals,faces,color,uv=uv,png=tex)
    cylinder(library,'disk',sides=32)
    mine=Assembly()
    mine.drum((0,.09,0),.48,.18,0x363431)
    mine.drum((0,.195,0),.2,.05,0xfc4615)
    mine.save(library,'mine')
    for i,name in enumerate(['health','turbo','mines','missiles','shield']):
        tex=folder/f'assets/images/{name}.png'
        # Opaque world props need actual cutouts. Trace the alpha runs and merge
        # adjacent rows so depth, fog and occlusion still work at any distance.
        rgba=subprocess.check_output(['ffmpeg','-v','error','-i',str(tex),'-pix_fmt','rgba','-f','rawvideo','-'])
        assert len(rgba)==128*128*4
        spans={}
        v,uv,t=[],[],[]
        for y in range(129):
            row=rgba[y*512+3:(y+1)*512:4]
            edges=[x for x in range(len(row)+1) if (x>0 and row[x-1]>=128)!=(x<len(row) and row[x]>=128)]
            runs=set(zip(edges[::2],edges[1::2]))
            for a,b in sorted(set(spans)-runs):
                h=spans.pop((a,b))
                k=len(v)
                for x,z in ((a,y),(b,y),(b,h),(a,h)):
                    v.append((x/64-1,1-z/64,0))
                    uv.append((x/128,z/128))
                t.extend((k+i,k+j,k+l) for i,j,l in ((0,1,2),(2,3,0),(2,1,0),(0,3,2)))
            for run in runs: spans.setdefault(run,y)
        library.add('icon'+str(i+1),v,[(0,0,1)]*len(v),t,uv=uv,png=tex)
    library.save(folder/'assets/arena.glb')
    woods.save(folder/'assets/woods0.glb')
    with (folder/'grove.h').open('w') as out:
        print('// Generated by export.py from TankRumbleBoard. Shared full-detail meshes.',file=out)
        print('static const LcScenery grove[] = {',file=out)
        for key, rows in sorted(placements.items()):
            print('    {"%s",0xdde1ff,%d,(const LcPlacement[]){'%(key,len(rows)),file=out)
            for p,yaw,scale in rows:
                print('        {%s,%.7ff,%.7ff},'%(vector(p),yaw,scale),file=out)
            print('    }},',file=out)
        print('};',file=out)


if '--geometry' not in sys.argv:
    import_media(folder,project)
icons()
with (folder/'layout.h').open('w') as out:
    baked_layout(out)
    vehicles(out)
forest()
kit()
