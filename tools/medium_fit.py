"""Fit the complete supplied medium character to the original female scale.

Run with background Blender. This creates a separate textured character asset;
it does not graft native body parts onto the donor or change the shared rig.
"""
import argparse
from collections import defaultdict
from copy import deepcopy
import hashlib
import io
import json
import math
from pathlib import Path
import struct
import sys

import bpy
import bmesh
from PIL import Image
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform

sys.path.insert(0, str(Path(__file__).resolve().parent))
from secondary_mesh import Vertex, read_part, skin_weights


def smooth(a, b, x):
    t = max(0, min(1, (x-a)/(b-a)))
    return t*t*(3-2*t)


def curve(keys, x):
    """Monotone cubic registration, without creases at body landmarks."""
    slope = [(b[1]-a[1])/(b[0]-a[0]) for a,b in zip(keys, keys[1:])]
    tangent = [slope[0]]
    for a,b in zip(slope, slope[1:]):
        tangent.append(2*a*b/(a+b) if a*b > 0 else 0)
    tangent.append(slope[-1])
    if x <= keys[0][0]:
        return keys[0][1]+(x-keys[0][0])*tangent[0]
    if x >= keys[-1][0]:
        return keys[-1][1]+(x-keys[-1][0])*tangent[-1]
    for i, ((a,p),(b,q)) in enumerate(zip(keys,keys[1:])):
        if a <= x <= b:
            t=(x-a)/(b-a)
            return ((2*t**3-3*t*t+1)*p+(t**3-2*t*t+t)*(b-a)*tangent[i]
                    +(-2*t**3+3*t*t)*q+(t**3-t*t)*(b-a)*tangent[i+1])


def interpolate(stations, values, x):
    i=next((i for i in range(len(stations)-1) if x <= stations[i+1]), len(stations)-2)
    t=max(0,min(1,(x-stations[i])/(stations[i+1]-stations[i])))
    return tuple(a+(b-a)*t for a,b in zip(values[i],values[i+1]))


def section_center(points, axes):
    if len(points)<8:
        raise RuntimeError('Missing donor limb section')
    result=[]
    for axis in axes:
        values=sorted(p[axis] for p in points)
        trim=int(.02*len(values))
        result.append((values[trim]+values[-trim-1])*.5)
    return result


def registration(points):
    arm_stations=(.15,.20,.24,.28,.32)
    leg_stations=(.075,.13,.20,.30,.36,.45,.53)
    arms={};legs={}
    for side in (-1,1):
        arms[side]=[section_center([p for p in points if abs(side*p[0]-x)<.005
                                   and .80<p[1]<.915],(1,2)) for x in arm_stations]
        legs[side]=[section_center([p for p in points if abs(p[1]-y)<.006
                                   and side*p[0]>.025],(0,2)) for y in leg_stations]
    height=[(0,0),(.075,.133),(.35,.475),(.58,.778),(.67,.91),(.73,1.0),
            (.83,1.13),(.875,1.185),(.91,1.26),(.955,1.315),(1.035,1.555),
            (1.150996685,1.7414)]
    def fit(p):
        x,y,z=p;side=-1 if x<0 else 1;u=abs(x)
        target=Vector((2*x,curve(height,y),2.2*(z-.012)))
        # Bring the legs under the shared hip/knee/ankle line; retain the donor
        # boots and toes, with proportions comparable to the native trousers.
        cx,cz=interpolate(leg_stations,legs[side],y)
        leg=Vector((side*.09126+1.9*(x-cx),target.y,1.9*(z-cz)+.006))
        target=target.lerp(leg,1-smooth(.50,.61,y))
        # One arm-length factor matches the original hand-to-hand span. Local
        # cross-sections follow the donor contours at native limb thickness.
        cy,cz=interpolate(arm_stations,arms[side],u)
        arm=Vector((1.8*x,1.185+2.65*(y-cy),2.65*(z-cz)))
        amount=smooth(.085,.15,u)*smooth(.78,.84,y)*(1-smooth(.915,.955,y))
        target=target.lerp(arm,amount)
        # Enlarge the donor's own face and compact the outer hair spikes.
        hx=2.5*u if u<=.08 else .20+.04*(1-math.exp(-2.5*(u-.08)/.04))
        head=Vector((side*hx,target.y,2.4*z))
        target=target.lerp(head,smooth(.90,.96,y))
        return target
    return fit,dict(height_landmarks=height,arm_centers=arms,leg_centers=legs,
                    arm_length_scale=1.8,arm_radial_scale=2.65,leg_radial_scale=1.9,
                    face_width_scale=2.5)


def read_glb(path):
    raw=path.read_bytes();length=struct.unpack_from('<I',raw,12)[0]
    return json.loads(raw[20:20+length]),raw[28+length:]


def export_glb(path, vertices, triangles, source, rig):
    donor,texture_data=read_glb(source);template,rig_data=read_glb(rig)
    inverse=template['bufferViews'][0]
    inv=rig_data[inverse.get('byteOffset',0):inverse.get('byteOffset',0)+inverse['byteLength']]
    binary=bytearray(inv);views=[dict(buffer=0,byteOffset=0,byteLength=len(inv))]
    def append(data, **extra):
        binary.extend(bytes(-len(binary)%4));start=len(binary);binary.extend(data)
        views.append(dict(buffer=0,byteOffset=start,byteLength=len(data),**extra))
        return len(views)-1
    rows=bytearray()
    for v in vertices:
        skin=list(skin_weights(v.skin).items());skin += [(0,0)]*(4-len(skin))
        rows+=struct.pack('<8f4B4f',*v.position,*v.normal,*v.uv,
                          *[j for j,w in skin],*[w for j,w in skin])
    vertex_view=append(rows,byteStride=52)
    index_view=append(b''.join(struct.pack('<3I',*t) for t in triangles))
    accessors=[dict(bufferView=0,componentType=5126,count=len(template['skins'][0]['joints']),type='MAT4')]
    for offset,kind,code in [(0,'VEC3',5126),(12,'VEC3',5126),(24,'VEC2',5126),
                              (32,'VEC4',5121),(36,'VEC4',5126)]:
        a=dict(bufferView=vertex_view,byteOffset=offset,componentType=code,count=len(vertices),type=kind)
        if offset==0:
            a.update(min=[min(v.position[d] for v in vertices) for d in range(3)],
                     max=[max(v.position[d] for v in vertices) for d in range(3)])
        accessors.append(a)
    accessors.append(dict(bufferView=index_view,componentType=5125,count=3*len(triangles),type='SCALAR'))
    images=[]
    for image in donor['images']:
        view=donor['bufferViews'][image['bufferView']];start=view.get('byteOffset',0)
        encoded=texture_data[start:start+view['byteLength']]
        if image['mimeType']!='image/png':
            stream=io.BytesIO()
            Image.open(io.BytesIO(encoded)).save(stream,format='PNG')
            encoded=stream.getvalue()
        images.append(dict(bufferView=append(encoded),mimeType='image/png'))
    doc={k:deepcopy(template[k]) for k in ('scene','scenes','nodes','skins')}
    doc.update(asset=dict(version='2.0',generator='Licornus complete medium fit'),
               meshes=[dict(name='Medium fitted female',primitives=[dict(
                   attributes=dict(POSITION=1,NORMAL=2,TEXCOORD_0=3,JOINTS_0=4,WEIGHTS_0=5),indices=6,material=0)])],
               accessors=accessors,bufferViews=views,images=images,textures=donor['textures'],
               samplers=donor.get('samplers',[]),materials=donor['materials'])
    binary.extend(bytes(-len(binary)%4));doc['buffers']=[dict(byteLength=len(binary))]
    data=json.dumps(doc,separators=(',',':')).encode();data+=b' '*(-len(data)%4)
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_bytes(struct.pack('<4sIII4s',b'glTF',2,28+len(data)+len(binary),len(data),b'JSON')
                     +data+struct.pack('<I4s',len(binary),b'BIN\0')+binary)


def bounds(points):
    return [[min(p[d] for p in points),max(p[d] for p in points)] for d in range(3)]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source',type=Path,required=True)
    parser.add_argument('--reference',type=Path,default=Path('build/secondary-baseline/body0_1.part'))
    parser.add_argument('--rig',type=Path,default=Path('assets/characters/humanoid.glb'))
    parser.add_argument('--out',type=Path,default=Path('assets/characters/medium-fit.glb'))
    parser.add_argument('--blend',type=Path)
    args=parser.parse_args(sys.argv[sys.argv.index('--')+1:])
    reference=[];reference_faces=[];counts={}
    for path in (args.reference,Path('assets/characters/head1.part'),Path('assets/characters/hair21.part')):
        v,t=read_part(path);offset=len(reference)
        reference.extend(v);reference_faces.extend(tuple(i+offset for i in tri) for tri in t)
        counts[path.name]=dict(vertices=len(v),triangles=len(t))
    target=len(reference_faces)
    host_positions=[Vector(v.position) for v in reference]
    bvh=BVHTree.FromPolygons(host_positions,reference_faces,all_triangles=True)
    rig,_=read_glb(args.rig)
    joints={rig['nodes'][n]['name']:i for i,n in enumerate(rig['skins'][0]['joints'])}
    # The donor's relaxed fingers do not follow the native finger rest pose.
    # Keep their shape on the hand until those joints are fitted separately.
    parents={child:i for i,node in enumerate(rig['nodes']) for child in node.get('children',[])}
    hand_joints={}
    for joint,node in enumerate(rig['skins'][0]['joints']):
        ancestor=node
        while ancestor in parents:
            ancestor=parents[ancestor]
            name=rig['nodes'][ancestor].get('name','')
            if name in ('LeftHand','RightHand'):
                hand_joints[joint]=joints[name]
                break
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(args.source))
    obj=max((o for o in bpy.context.scene.objects if o.type=='MESH'),key=lambda o:len(o.data.vertices))
    points=[]
    for v in obj.data.vertices:
        w=obj.matrix_world@v.co;points.append((w.x-.005,w.z,-w.y))
    source_triangles=sum(len(p.vertices)-2 for p in obj.data.polygons)
    fit,parameters=registration(points)
    obj.matrix_world.identity()
    for v,p in zip(obj.data.vertices,points):
        q=fit(p);v.co=(q.x,-q.z,q.y)
    bpy.context.view_layer.objects.active=obj
    for o in bpy.context.selected_objects:o.select_set(False)
    obj.select_set(True)
    if obj.data.has_custom_normals:
        bpy.ops.mesh.customdata_custom_splitnormals_clear()
    # Join coincident geometry across imported UV splits; UVs remain per-loop.
    # Otherwise decimation retains thousands of artificial boundary vertices.
    bm=bmesh.new();bm.from_mesh(obj.data)
    bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=1e-6)
    bm.to_mesh(obj.data);bm.free()
    modifier=obj.modifiers.new('Original female triangle budget','DECIMATE')
    modifier.ratio=target/source_triangles;modifier.use_collapse_triangulate=True
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    for face in obj.data.polygons:face.use_smooth=True
    obj.data.use_auto_smooth=False
    obj.data.update();obj.data.calc_loop_triangles();obj.data.calc_normals_split()
    obj.name='Medium fitted female'
    def binding(p):
        if p.y>=1.33:
            return {joints['Head']:1}
        point,normal,index,distance=bvh.find_nearest(p)
        tri=reference_faces[index];a,b,c=[host_positions[i] for i in tri]
        weights=barycentric_transform(point,a,b,c,Vector((1,0,0)),Vector((0,1,0)),Vector((0,0,1)))
        skin=defaultdict(float)
        if not all(math.isfinite(w) for w in weights) or sum(max(0,w) for w in weights)<1e-6:
            return reference[min(tri,key=lambda i:(host_positions[i]-point).length_squared)].skin
        for vertex,w in zip((reference[i] for i in tri),weights):
            for j,value in vertex.skin.items():skin[j]+=max(0,w)*value
        return skin_weights(skin)
    vertex_skin={}
    for v in obj.data.vertices:
        skin=defaultdict(float)
        for joint,weight in binding(Vector((v.co.x,v.co.z,-v.co.y))).items():
            skin[hand_joints.get(joint,joint)]+=weight
        vertex_skin[v.index]=skin_weights(skin)
    vertices=[];triangles=[];lookup={};uvs=obj.data.uv_layers.active.data
    for face in obj.data.loop_triangles:
        tri=[]
        for i in face.loops:
            loop=obj.data.loops[i];v=obj.data.vertices[loop.vertex_index];uv=uvs[i].uv
            key=(v.index,tuple(round(x,7) for x in uv))
            if key not in lookup:
                lookup[key]=len(vertices)
                vertices.append(Vertex((v.co.x,v.co.z,-v.co.y),
                                       (v.normal.x,v.normal.z,-v.normal.y),
                                       (uv.x,1-uv.y),vertex_skin[v.index]))
            tri.append(lookup[key])
        triangles.append(tuple(tri))
    export_glb(args.out,vertices,triangles,args.source,args.rig)
    metrics=dict(source=args.source.name,source_sha256=hashlib.sha256(args.source.read_bytes()).hexdigest(),
                 source_triangles=source_triangles,reference_parts=counts,target_triangles=target,
                 vertices=len(vertices),triangles=len(triangles),
                 reference_bounds=bounds([v.position for v in reference]),
                 fitted_bounds=bounds([v.position for v in vertices]),registration=parameters,
                 rig_sha256=hashlib.sha256(args.rig.read_bytes()).hexdigest(),
                 note='Complete source character, texture-preserving simplification; shared-rig skin transfer. Fingers retain the relaxed source pose on the hand joints. No host body geometry grafted.')
    args.out.with_suffix('.json').write_text(json.dumps(metrics,indent=2)+'\n')
    if args.blend:
        args.blend.parent.mkdir(parents=True,exist_ok=True)
        bpy.ops.wm.save_as_mainfile(filepath=str(args.blend))
    print(json.dumps({k:metrics[k] for k in ('target_triangles','vertices','triangles','reference_bounds','fitted_bounds')},indent=2),flush=True)


if __name__=='__main__':main()
