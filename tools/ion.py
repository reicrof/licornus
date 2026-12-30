"""Import the shared Ion disc and both armour fits. ufbx is only needed for suits."""
from pathlib import Path
import json
import struct
import sys
from parts import Library

root = Path(__file__).resolve().parents[1]


def stream(path):
    with path.open('rb') as file:
        count, sections = struct.unpack('<ii',file.read(8))
        points = list(struct.iter_unpack('<3f3h2fBB',file.read(28*count)))
        groups = []
        for _ in range(sections):
            size, = struct.unpack('<i',file.read(4))
            groups.append(list(struct.iter_unpack('<III',file.read(4*size))))
        if file.read(1):
            raise ValueError('Unexpected Ion mesh format')
    return points, groups


def equipment(src, part, lib):
    vertices, groups = stream(src/f'Ion{part}.bytes')
    for j, group in enumerate(groups):
        order, triangles = {}, []
        for a,b,c in group:
            triangles.append([order.setdefault(i,len(order)) for i in (a,c,b)])
        lib.add(part.lower()+str(j),
                [(-vertices[i][0],vertices[i][1],vertices[i][2]) for i in order],
                [(-vertices[i][3]/32767,vertices[i][4]/32767,vertices[i][5]/32767) for i in order],
                triangles,metal=.3,rough=.36)


def bindings(assets):
    # Unity supplies the order of the source skin clusters. Derive target indices from the real GLB.
    import ufbx
    fbx = assets/'Kevin Iglesias/Human Character Dummy/Models/HumanCharacterDummy_M.fbx'
    scene = ufbx.load_file(str(fbx))
    mesh = scene.meshes[0]
    skin = mesh.skin_deformers[0]
    clusters = list(skin.clusters)
    nodes = [c.bone_node for c in clusters]
    glb = (root/'assets/characters/humanoid.glb').read_bytes()
    data = json.loads(glb[20:20+struct.unpack_from('<I', glb,12)[0]])
    names = [data['nodes'][i]['name'] for i in data['skins'][0]['joints']]

    def joint(index):
        stem, _, side = nodes[index].name.removeprefix('B-').partition('.')
        stem = {'forearm':'LowerArm','thigh':'UpperLeg','shin':'LowerLeg'}.get(stem,stem)
        return names.index({'L':'Left','R':'Right','':''}[side]+stem[0].upper()+stem[1:])

    # Plate vertices encode the fraction of chest influence, as in IonEquipment.
    def bind(tag):
        if not tag & 128:
            return joint(tag),0,0,0,1,0,0,0
        fraction = (tag & 127)*.01
        if fraction>1:
            raise ValueError('Invalid chest plate influence')
        return names.index('Spine'),names.index('Chest'),0,0,1-fraction,fraction,0,0
    # Both rigs are in a T pose, but the dummy's shoulders sit a quarter metre
    # above the shared character. Warp all plates with the same continuous map
    # so that two vertices at a seam still agree across a change of skin weights.
    targets = {}
    def walk(index, parent):
        node = data['nodes'][index]
        p = tuple(a+b for a,b in zip(parent,node.get('translation',(0,0,0))))
        targets[node['name']] = p
        for child in node.get('children',[]):
            walk(child,p)
    walk(data['skins'][0]['joints'][0], (0,0,0))
    anchors = {node.name:tuple(x*scene.settings.unit_meters for x in c.bind_to_world.c3)
               for c,node in zip(clusters,nodes)}
    def knots(axis, landmarks):
        return [(0,0)]+[(abs(anchors[src][axis]),abs(targets[dst][axis])) for src,dst in landmarks]
    across=knots(0,[('B-upperArm.R','RightUpperArm'),('B-forearm.R','RightLowerArm'),('B-hand.R','RightHand')])
    up=knots(1,[('B-foot.R','RightFoot'),('B-shin.R','RightLowerLeg'),('B-thigh.R','RightUpperLeg'),
                ('B-hips','Hips'),('B-spine','Spine'),('B-chest','Chest'),('B-upperArm.R','RightUpperArm')])
    def warp(v,axis):
        for (x0,y0),(x1,y1) in zip(axis,axis[1:]):
            if v<=x1:
                return y0+(v-x0)*(y1-y0)/(x1-x0)
        return y1+.85*(v-x1)
    def fit(x,y,z):
        # Keep the breastplate proud of the round torso and the hands covered.
        return (-1 if x<0 else 1)*warp(abs(x),across),warp(y,up),z*.91
    return bind,fit


def suits(src, bind, fit_vertex):
    for fit, variant in enumerate(['','Female']):
        vertices, (triangles,) = stream(src/f'IonSuit{variant}.bytes')
        output = root/f'assets/characters/body7_{fit}.part'
        with output.open('wb') as file:
            file.write(struct.pack('<II',len(vertices),len(triangles)*3))
            for x,y,z,nx,ny,nz,_,_,joint,finish in vertices:
                x,y,z=fit_vertex(x,y,z)
                slot = (5,7,1,9,4)[finish]
                file.write(struct.pack('<8f4B4f', x,y,z,nx/32767,ny/32767,nz/32767,
                                       (slot+.5)/16,.0625,*bind(joint)))
            for a,b,c in triangles:
                file.write(struct.pack('<3I',a,c,b))


if __name__ == '__main__':
    assets = Path(sys.argv[1])/'Assets'
    src = assets/'MiniGames/Ultimatron/Resources'
    lib = Library()
    equipment(src,'Disc',lib)
    lib.save(root/'assets/ion_disc.glb')
    suits(src, *bindings(assets))
    from ion_guard import guard
    guard(assets.parent)
