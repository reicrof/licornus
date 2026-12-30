"""Bake bird shapes from the Living Birds legacy FBX rig. No runtime importer required."""
from math import sin, cos, tau
from pathlib import Path
import sys
import tempfile
import subprocess
import ufbx

folder = Path(__file__).resolve().parent
sys.path.insert(0, str(folder.parents[1]/'tools'))
from fbx_parts import add_uv_mesh, transform, triangle_normal
from gamejam import import_media
from parts import Library, cylinder, cuboid

project = Path(sys.argv[1])
birds = project/'Assets/living birds'
lib = Library()


def skin_pose(action, frame):
    source = ufbx.load_file(str(birds/f'animations/bird@{action}.FBX'))
    sample = ufbx.evaluate_scene(source, source.anim, frame/30, evaluate_skinning=True)
    mesh = sample.meshes[0]
    skin = mesh.skin_deformers[0]
    clusters = list(skin.clusters)
    matrices = [c.geometry_to_world for c in clusters]
    result = []
    for v in skin.vertices:
        weights = [skin.weights[v.weight_begin+k] for k in range(v.num_weights)]
        result.append([(matrices[w.cluster_index], w.weight) for w in weights])
    return result


def deform(verts, pose):
    if len(verts) != len(pose):
        raise ValueError("The animation and bird vertex counts differ")
    out = []
    for vertex, weights in zip(verts, pose):
        vectors = [[x*w for x in transform(m, vertex)] for m, w in weights]
        out.append(tuple(sum(axis)*.051 for axis in zip(*vectors)))
    return out


def flock(tmp):
    poses = dict(rest=skin_pose("watch01", 0), peck=skin_pose("peck", 22),
                 up=skin_pose("flyStraight", 0), down=skin_pose("flyStraight", 8),
                 fallen=skin_pose("die", 30))
    for name, model, pattern in [('robin','robin','robin'), ('jay','blueJay','blueJay'),
                                 ('cardinal','cardinal','cardinal'), ('chickadee','littleBird','chickadee'),
                                 ('crow','crow','crow'), ('finch','littleBird','goldfinch'),
                                 ('sparrow','littleBird','sparrow')]:
        scene = ufbx.load_file(str(birds/f'models/{model}.FBX'))
        mesh = scene.meshes[0]
        texture, = [p for p in (birds/'Materials-Textures').glob('*.png')
                    if p.stem.lower() == pattern.lower()+'diffuse']
        subprocess.run(['ffmpeg','-loglevel','error','-i',texture,'-vf','scale=512:512',
                        tmp/texture.name],check=True)
        keys = {k:deform(mesh.vertices,v) for k,v in poses.items()}
        add_uv_mesh(lib, name, mesh, keys.pop("rest"), tmp/texture.name, keys, smooth=True)


def scenery():
    base = project/'Assets/Skyden_Games/Low Poly Environment'
    scene = ufbx.load_file(str(base/'Low Poly Environment.fbx'))
    nodes = list(scene.nodes)
    for node in nodes:
        name = node.name.lower().replace(' ','')
        if name not in ('tree1','tree2','rock1','rock2','rock3','rock5'):
            continue
        mesh = node.mesh
        points = [transform(node.geometry_to_world, p) for p in mesh.vertices]
        low, high = (list(map(f, zip(*points))) for f in (min,max))
        width, height, depth = (a-b for a,b in zip(high,low))
        cx, _, cz = ((a+b)/2 for a,b in zip(high,low))
        diameter = height if name.startswith('tree') else max(width,depth)
        fitted = [((x-cx)/diameter,(y-low[1])/height,(z-cz)/diameter) for x,y,z in points]
        add_uv_mesh(lib, name, mesh, fitted, base/'Textures/Colors BaseColor.png')


def profile(curve, color, sides=12, lean=0):
    points, normals, faces = [], [], []
    def ring(k, angle):
        radius, y = curve[k]
        return radius*cos(angle) + lean*max(y-.099,0), y, radius*sin(angle)
    for j in range(len(curve)-1):
        for i in range(sides):
            a, b = tau*i/sides, tau*(i+1)/sides
            q = [ring(j,a),ring(j+1,a),ring(j+1,b),ring(j,b)]
            for indices in ((0,1,2),(0,2,3)):
                t = [q[k] for k in indices]
                if len(set(t)) != 3:
                    continue
                faces.append(tuple(range(len(points), len(points)+3)))
                points.extend(t)
                normals.extend([triangle_normal(*t)]*3)
    lib.add("acorn",points,normals,faces,color)


import_media(folder, project)
with tempfile.TemporaryDirectory() as tmp:
    flock(Path(tmp))
scenery()
cuboid(lib,'turf')
cuboid(lib,'rim',depth=.037)
cylinder(lib,'earth')
profile([(0,-.145),(.026,-.128),(.064,-.099),(.095,-.045),(.104,.025),(.087,.061),(0,.061)],0xffbf39)
profile([(0,.025),(.117,.025),(.126,.045),(.117,.076),(.077,.101),(0,.11)],0x875024)
profile([(0,.099),(.017,.099),(.011,.143),(0,.148)],0x704117,6,.35)
lib.save(folder/'assets/forest.glb')
