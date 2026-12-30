#!/usr/bin/env python3
"""Add a small secondary-motion rig to the shared humanoid and casual garment.

Run once after tools/export.py, or use --source to repeat from an unmodified export.
Existing animation tracks retain their names and hierarchy. Three independent
female chest targets rebuild the clothed surface. Local refinement adds deformation detail
without subdividing the whole character.
"""
import argparse
import json
import math
from pathlib import Path
import struct
from collections import defaultdict
from copy import deepcopy
from functools import lru_cache

from secondary_morphs import breast_target, write_runtime, attachment

from secondary_mesh import read_part, write_part, refine, surface_normals, skin_weights, close_small_holes, key

MALE_SIZE_KEYS = (.6, .8, 1., 1.25, 1.5)
FEMALE_SIZE_KEYS = (.3, .45, .6, .8, 1.)

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--source', type=Path, default=Path('assets/characters'))
parser.add_argument('--out', type=Path, default=Path('assets/characters'))
parser.add_argument('--breast-scale', type=float, default=1,
                    help='Legacy option; the rebuilt female chest is controlled by its target profiles')
parser.add_argument('--pelvis-scale', type=float, default=1,
                    help='Rounded male garment profile (0 = original, up to 2)')
parser.add_argument('--detail', type=int, choices=range(4), default=3,
                    help='Maximum local refinement passes (0 disables refinement)')
parser.add_argument('--fit', type=int, choices=(0,1), help='Rebuild only the male (0) or female (1) garment')
parser.add_argument('--cage-morph-header', type=Path, help='Write matching runtime cage sculpt coefficients')
args = parser.parse_args()
if args.cage_morph_header:
    write_runtime(args.cage_morph_header)
if not math.isfinite(args.breast_scale) or not 1 <= args.breast_scale <= 3:
    parser.error('--breast-scale must be between 1 and 3')
if not math.isfinite(args.pelvis_scale) or not 0 <= args.pelvis_scale <= 2:
    parser.error('--pelvis-scale must be between 0 and 2')

def smooth(a, b, x):
    t = min(1, max(0, (x-a)/(b-a)))
    return t*t*(3-2*t)

def region(position, fit):
    x, y, z = position
    return (abs(x) < .24 and .86 < y < 1.34 and z > .025) if fit else (
            abs(x) < .15 and .60 < y < .90 and z > .025)

def male_profile(position, size=1):
    """Retain the existing rounded male garment profile."""
    x,y,z=position
    gate = (smooth(.025, .105, z) * smooth(.61, .68, y)
            * (1-smooth(.80, .89, y)) * (1-smooth(.09, .15, abs(x))))
    spread = size**.35
    swell = math.exp(-(x/(.065*spread))**2 - ((y-.735)/(.085*spread))**2) * gate * args.pelvis_scale
    return (x, y-.008*swell*size, z+.075*swell*size)


def size_velocity(p, fit):
    """Local isotropic expansion, smoothly attached to the unchanged body."""
    x, y, z = p
    mask = (smooth(.10, .17, z) * smooth(.58, .69, y)
            * (1-smooth(.79, .90, y)) * (1-smooth(.065, .145, abs(x))))
    anchor = (0, .775, .075)
    return tuple(mask*(v-a) for v,a in zip(p,anchor))


@lru_cache(maxsize=None)
def reshape(position, fit, size=1):
    """Blend breast endpoint sculpts; retain the male localized growth field."""
    if fit:
        return breast_target(position, size)
    p = male_profile(position)
    if size == 1 or not any(size_velocity(p, fit)):
        return p
    # Integrate a smooth flow so the attachment cannot turn inside out at the
    # slider endpoints. In the free region dp/d(log(size))=p-anchor gives
    # uniform linear scaling and cubic volume/mass scaling.
    h = math.log(size)/12
    def step(a,b,t):
        return tuple(x+t*y for x,y in zip(a,b))
    for _ in range(12):
        a = size_velocity(p,fit)
        b = size_velocity(step(p,a,h/2),fit)
        c = size_velocity(step(p,b,h/2),fit)
        d = size_velocity(step(p,c,h),fit)
        p = tuple(v+h*(aa+2*bb+2*cc+dd)/6 for v,aa,bb,cc,dd in zip(p,a,b,c,d))
    return p

raw = (args.source/'humanoid.glb').read_bytes()
end = 20 + struct.unpack_from('<I', raw, 12)[0]
doc = json.loads(raw[20:end])
binary = raw[end+8:]
nodes = doc['nodes']
if any(n.get('name', '').startswith('Secondary.') for n in nodes):
    raise SystemExit('Already prepared. Use --source with an unmodified export.')
joints = doc['skins'][0]['joints']
chest_joint = next(j for j, node in enumerate(joints) if nodes[node].get('name') == 'Chest')
hips_joint = next(j for j, node in enumerate(joints) if nodes[node].get('name') == 'Hips')
arm_joints = {j for j, node in enumerate(joints)
              if any(part in nodes[node].get('name', '') for part in ('Arm', 'Shoulder'))}
leg_joints = {j for j, node in enumerate(joints) if 'Leg' in nodes[node].get('name', '')}
parents = {c: i for i, n in enumerate(nodes) for c in n.get('children', [])}
if any('matrix' in n or n.get('rotation', [0,0,0,1]) != [0,0,0,1]
       or n.get('scale', [1,1,1]) != [1,1,1] for n in nodes):
    raise SystemExit('This prototype authoring pass expects the shared translation-only rest rig.')
if len(joints) + 13 > 64:
    raise SystemExit('The augmented rig would exceed the current ragdoll snapshot budget.')

def world(index):
    t = list(nodes[index].get('translation', [0, 0, 0]))
    if index in parents:
        t = [a+b for a, b in zip(t, world(parents[index]))]
    return t

helpers = []
for side, sign in [('L', -1), ('R', 1)]:
    for k, p in enumerate([(.095, 1.15, .065), (.10, 1.13, .165),
                           (.105, 1.055, .145), (.045, 1.09, .13)]):
        position = (sign*p[0], p[1], p[2])
        helpers.append((f'Secondary.Chest.{side}.{k}', 'Chest', reshape(position, 1) if k else position))
for k, p in enumerate([(0, .80, .065), (0, .755, .135), (0, .70, .14)]):
    helpers.append((f'Secondary.Pelvis.{k}', 'Hips', reshape(p, 0) if k else p))
for side, sign in [('L', -1), ('R', 1)]:
    helpers.append((f'Secondary.Pelvis.{side}', 'Hips', reshape((sign*.027, .69, .10), 0)))

matrices = bytearray()
entries = []
for name, parent, position in helpers:
    parent_index = next(i for i, n in enumerate(nodes) if n.get('name') == parent)
    parent_position = world(parent_index)
    node_index = len(nodes)
    joint_index = len(joints)
    nodes[parent_index].setdefault('children', []).append(node_index)
    nodes.append(dict(name=name, translation=[a-b for a, b in zip(position, parent_position)]))
    joints.append(node_index)
    matrices += struct.pack('<16f', 1,0,0,0, 0,1,0,0, 0,0,1,0, *[-x for x in position],1)
    entries.append(dict(name=name, joint=joint_index, position=position))

split = doc['bufferViews'][0]['byteLength']
doc['bufferViews'][0]['byteLength'] += len(matrices)
for view in doc['bufferViews'][1:]:
    view['byteOffset'] = view.get('byteOffset', 0) + len(matrices)
doc['accessors'][0]['count'] = len(joints)
binary = binary[:split] + matrices + binary[split:]
doc['buffers'][0]['byteLength'] = len(binary)
data = json.dumps(doc, separators=(',', ':')).encode()
data += b' ' * (-len(data) % 4)
args.out.mkdir(parents=True, exist_ok=True)
(args.out/'humanoid.glb').write_bytes(struct.pack('<4sIII4s', b'glTF', 2, 28+len(data)+len(binary), len(data), b'JSON')
                                    + data + struct.pack('<I4s', len(binary), b'BIN\0') + binary)

for fit in ((args.fit,) if args.fit is not None else (0,1)):
    size_keys = FEMALE_SIZE_KEYS if fit else MALE_SIZE_KEYS
    vertices, triangles = read_part(args.source/f'body0_{fit}.part')
    before = len(vertices), len(triangles)
    if not fit:
        vertices, triangles, patches = close_small_holes(vertices, triangles, lambda p: region(p, fit))
        print(f'Backed {patches} small male garment opening(s)')
    vertices, triangles = refine(vertices, triangles, lambda p: region(p, fit),
                                 edge_length=.012 if fit else .010, passes=args.detail)
    originals = deepcopy(vertices)
    selected_normals = []
    affected = 0
    for vertex in vertices:
        x, y, z = original = vertex.position
        position = reshape(original, fit)
        vertex.position = position
        selected_normals.append(region(original, fit) or (fit and attachment(original)>0))
        if fit:
            # Rebuilt ribcage belongs to Chest. Mixed arm/spine frames otherwise
            # buckle the authored small chest when the idle pose lowers the arms.
            # Fade the ownership with the same complete reconstruction envelope.
            ownership = attachment(original)/.98
            for joint in list(vertex.skin):
                if joint == chest_joint:
                    continue
                weight = ownership * vertex.skin[joint]
                vertex.skin[joint] -= weight
                vertex.skin[chest_joint] = vertex.skin.get(chest_joint, 0) + weight
            # A broad vertical transition supports the garment around the mass.
            # Stop before the sleeve; retain the authored chest/spine blend.
            amount = (smooth(.035,.135,z) * smooth(.86,1.06,y) * (1-smooth(1.13,1.34,y))
                      * (1-smooth(.14,.215,abs(x))))
            selected = entries[1:4] + entries[5:8]
            scales = (.085,.085,.13)
        else:
            # The expanding front volume belongs to the pelvis. Leaving its
            # edge on a thigh folds the enlarged surface when that leg bends.
            ownership = smooth(.001, .008, max(math.dist(original, reshape(original, fit, size))
                                               for size in size_keys))
            for joint in leg_joints & vertex.skin.keys():
                weight = ownership * vertex.skin[joint]
                vertex.skin[joint] -= weight
                vertex.skin[hips_joint] = vertex.skin.get(hips_joint, 0) + weight
            amount = (smooth(.035,.12,z) * smooth(.61,.70,y) * (1-smooth(.79,.88,y))
                      * (1-smooth(.045,.12,abs(x))))
            selected = entries[9:]
            scales = (.045,.055,.085)
        amount *= .90
        if amount < .001:
            continue
        weights = [(e['joint'], math.exp(-sum(((a-b)/s)**2 for a,b,s in zip(position,e['position'],scales))))
                   for e in selected]
        weights = sorted(weights, key=lambda v: -v[1])[:3]
        total = sum(w for _, w in weights)
        blended = {j: w*(1-amount) for j, w in vertex.skin.items()}
        for j, w in weights:
            blended[j] = blended.get(j, 0) + amount*w/total
        vertex.skin = skin_weights(blended)
        affected += 1
    # Palette/UV splits represent the same cloth point. They must have the same
    # deformation weights or the size correction and jiggle can open a seam.
    seams = defaultdict(list)
    for i, original in enumerate(originals):
        if region(original.position, fit) or (fit and attachment(original.position)>0):
            seams[key(original.position)].append(i)
    for group in seams.values():
        weights = defaultdict(float)
        for i in group:
            for joint, weight in vertices[i].skin.items():
                weights[joint] += weight/len(group)
        for i in group:
            vertices[i].skin = skin_weights(weights)
    surface_normals(vertices, triangles, selected_normals, originals if fit else None)
    path = args.out/f'body0_{fit}.part'
    write_part(path, vertices, triangles)
    samples = []
    for size in size_keys:
        shape = deepcopy(originals)
        for v in shape:
            v.position = reshape(v.position, fit, size)
        normals = list(selected_normals)
        if size != 1:
            moved = [math.dist(v.position, base.position) > 1e-8 for v,base in zip(shape,vertices)]
            for triangle in triangles:
                if any(moved[i] for i in triangle):
                    for i in triangle:
                        normals[i] = True
        surface_normals(shape, triangles, normals, originals if fit else vertices if size != 1 else None)
        samples.append(shape)
    # Sparse authored positions/normals at five sizes. The runtime compensates
    # weighted helper scaling before skinning, independently of physics offsets.
    roots = {e['joint']: entries[i//4*4 if i < 8 else 8]['position']
             for i, e in enumerate(entries)}
    records = bytearray()
    count = 0
    for i, vertex in enumerate(vertices):
        influence = sum(w for j, w in vertex.skin.items() if j in roots)
        if not influence and all(math.dist(vertex.position, shape[i].position) < 1e-8 and
                                 math.dist(vertex.normal, shape[i].normal) < 1e-8 for shape in samples):
            continue
        anchor = [sum(w*roots[j][d] for j, w in vertex.skin.items() if j in roots) for d in range(3)]
        records += struct.pack('<I34f', i, influence, *anchor,
                               *(x for shape in samples for x in (*shape[i].position, *shape[i].normal)))
        count += 1
    checksum = 2166136261
    for value in path.read_bytes():
        checksum = ((checksum ^ value)*16777619) & 0xffffffff
    header = (struct.pack('<4sIIII5f', b'SSZ2', len(vertices), count, checksum, 1, *size_keys) if fit
              else struct.pack('<4sIII5f', b'SSZ1', len(vertices), count, checksum, *size_keys))
    path.with_suffix('.sizes').write_bytes(header + records)
    print(f'Fit {fit}: vertices {before[0]} -> {len(vertices)}, triangles {before[1]} -> {len(triangles)}, '
          f'{affected} weighted vertices, {count} size-corrected vertices')

# Runtime reads names from the authored rig metadata, never assumes joint order.
(args.out/'secondary.cfg').write_text('\n'.join(e['name'] for e in entries)+'\n')
print(f'Added {len(entries)} helper joints to the shared rig')
