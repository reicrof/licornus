"""Transplant the medium model's torso and arms onto the shared rig.

Run in background Blender. The source GLB and original host export are read only.
The output is an authoring base at the neutral 60% chest size.
"""
import argparse
from collections import defaultdict
import hashlib
import json
import math
import struct
from pathlib import Path
import sys

import bpy
import bmesh
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform

sys.path.insert(0, str(Path(__file__).resolve().parent))
from secondary_mesh import Vertex, read_part, write_part, skin_weights


def smooth(a, b, x):
    t = max(0, min(1, (x-a)/(b-a)))
    return t*t*(3-2*t)


def fit_arms(points):
    """Keep donor arm contours, aligned with the shared elbow/wrist pivots.

    The donor has slightly shorter, downward-sloping forearms. Register their
    centerlines before extending the graft, so a wrist join cannot create a
    sudden change in thickness or a bend in the neutral arm.
    """
    stations=(.24,.28,.32,.36,.40,.44,.48,.52)
    profiles={}
    for side in (-1,1):
        profile=[]
        for x in stations:
            section=[p for p in points if abs(side*p[0]-x)<.006 and 1.10<p[1]<1.27 and abs(p[2])<.08]
            if len(section)<8:
                raise RuntimeError('Donor arm section missing')
            center=[]
            for d in (1,2):
                values=sorted(p[d] for p in section)
                trim=int(.02*len(values))
                center.append((values[trim]+values[-trim-1])*.5)
            profile.append(center)
        profiles[side]=profile
    result=[]
    for x,y,z in points:
        u=abs(x);side=-1 if x<0 else 1
        k=max(0,min(len(stations)-2,int((u-stations[0])/.04)))
        t=max(0,min(1,(u-stations[k])/(stations[k+1]-stations[k])))
        cy,cz=[a+(b-a)*t for a,b in zip(profiles[side][k],profiles[side][k+1])]
        upper=smooth(1.08,1.14,y)
        blend=smooth(.18,.28,u)*upper
        # Slightly fuller cross-sections bridge the donor proportions to the
        # retained stylized hands without the old upper-arm bulge.
        result.append((x+side*.05*smooth(.18,.50,u)*upper,
                       y+blend*(1.185-cy+.12*(y-cy)),z+blend*(-cz+.12*(z-cz))))
    return result,profiles


def bisect(bm, point, normal):
    bmesh.ops.bisect_plane(bm, geom=list(bm.verts)+list(bm.edges)+list(bm.faces),
                          plane_co=point, plane_no=normal, dist=1e-6,
                          clear_inner=False, clear_outer=False)


def clip(bm, neck, arm, leg, keep_inside):
    for p,n in [((0,neck,0),(0,1,0)),((0,leg,0),(0,1,0)),
                ((arm,0,0),(1,0,0)),((-arm,0,0),(1,0,0)),((0,1.10,0),(0,1,0))]:
        bisect(bm,p,n)
    def inside(p):
        return leg-1e-6 < p.y < neck+1e-6 and (abs(p.x) < arm+1e-6 or p.y < 1.10)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if inside(f.calc_center_median()) != keep_inside], context='FACES')
    for v in list(bm.verts):
        if not v.link_faces:
            bm.verts.remove(v)


def boundary_loops(bm, planes=None):
    adj=defaultdict(list)
    for e in bm.edges:
        if e.is_boundary:
            if planes and not any(all(abs(v.co[axis]-value)<.0001 for v in e.verts) for axis,value in planes):
                continue
            a,b=e.verts;adj[a].append(b);adj[b].append(a)
    seen=set();loops=[]
    for start in adj:
        if start in seen:
            continue
        todo=[start];group=[]
        while todo:
            v=todo.pop()
            if v in seen:
                continue
            seen.add(v);group.append(v);todo.extend(adj[v])
        if any(len(adj[v]) != 2 for v in group):
            raise RuntimeError('Branched graft boundary '+str([(list(v.co),len(adj[v])) for v in group if len(adj[v])!=2][:8]))
        loops.append(group)
    return loops


def largest_component(bm):
    remaining=set(bm.verts);groups=[]
    while remaining:
        todo=[remaining.pop()];group=[]
        while todo:
            v=todo.pop();group.append(v)
            for e in v.link_edges:
                other=e.other_vert(v)
                if other in remaining:
                    remaining.remove(other);todo.append(other)
        groups.append(group)
    largest=max(groups,key=len)
    keep=set(largest)
    bmesh.ops.delete(bm,geom=[v for v in bm.verts if v not in keep],context='VERTS')


def identify(loops, neck, arm, leg):
    result={}
    for loop in loops:
        center=sum((v.co for v in loop),Vector())/len(loop)
        if max(abs(v.co.y-neck) for v in loop) < .0001:
            key='neck'
        elif max(abs(v.co.y-leg) for v in loop) < .0001:
            key='leg'+('L' if center.x < 0 else 'R')
        elif max(abs(abs(v.co.x)-arm) for v in loop) < .0001:
            key='arm'+('L' if center.x < 0 else 'R')
        else:
            continue
        if key in result:
            raise RuntimeError('Duplicate boundary '+key)
        result[key]=loop
    if set(result) != {'neck','armL','armR','legL','legR'}:
        raise RuntimeError('Missing graft boundaries: '+str([(len(v),list(sum((p.co for p in v),Vector())/len(v))) for v in loops]))
    return result


def ordered(loop, kind):
    center=sum((v.co for v in loop),Vector())/len(loop)
    axes=(2,1) if kind.startswith('arm') else (0,2)
    def angle(v):
        p=v.co-center
        return abs(math.atan2(p[axes[1]],p[axes[0]]))
    # Follow actual boundary edges. Sorting by angle breaks concave rings and
    # can silently leave tiny holes where a shirt cuff folds back on itself.
    members=set(loop)
    adj={v:[e.other_vert(v) for e in v.link_edges
            if e.is_boundary and e.other_vert(v) in members] for v in loop}
    if any(len(n)!=2 for n in adj.values()):
        raise RuntimeError('Invalid graft ring connectivity')
    start=min(loop,key=angle);walk=[start];previous=None;current=start
    while True:
        following=next(v for v in adj[current] if v!=previous)
        if following==start:
            break
        walk.append(following);previous,current=current,following
    if len(walk)!=len(loop):
        raise RuntimeError('Incomplete graft ring')
    area=sum(a.co[axes[0]]*b.co[axes[1]]-a.co[axes[1]]*b.co[axes[0]]
             for a,b in zip(walk,walk[1:]+walk[:1]))
    if area<0:
        walk=[walk[0]]+list(reversed(walk[1:]))
    lengths=[(a.co-b.co).length for a,b in zip(walk,walk[1:]+walk[:1])]
    total=sum(lengths);distance=0;ring=[]
    for v,length in zip(walk,lengths):
        ring.append((2*math.pi*distance/total,v));distance+=length
    return ring


def ring_sample(ring, angle):
    for i,(a,v) in enumerate(ring):
        b,w=ring[(i+1)%len(ring)]
        if i == len(ring)-1:
            b+=2*math.pi
        t=angle
        if t<a:
            t+=2*math.pi
        if a<=t<=b:
            return v.co.lerp(w.co,(t-a)/(b-a))
    raise RuntimeError('Ring parameter missing')


def bridge(bm, a, b):
    # Zipper the two angularly ordered loops, retaining every boundary vertex.
    ia=ib=0;na,nb=len(a),len(b)
    while ia<na or ib<nb:
        av=a[ia%na][1];bv=b[ib%nb][1]
        aa=a[(ia+1)%na][0]+(2*math.pi if ia+1>=na else 0)
        ba=b[(ib+1)%nb][0]+(2*math.pi if ib+1>=nb else 0)
        if ia<na and (ib>=nb or aa<ba):
            bm.faces.new((av,a[(ia+1)%na][1],bv));ia+=1
        else:
            bm.faces.new((av,b[(ib+1)%nb][1],bv));ib+=1


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--donor',type=Path,required=True)
    parser.add_argument('--host',type=Path,default=Path('build/secondary-baseline/body0_1.part'))
    parser.add_argument('--out',type=Path,default=Path(__file__).with_name('secondary_torso.part'))
    args=parser.parse_args(sys.argv[sys.argv.index('--')+1:])
    host_vertices,host_triangles=read_part(args.host)
    rig=(args.host.parent/'humanoid.glb').read_bytes()
    rig=json.loads(rig[20:20+struct.unpack_from('<I',rig,12)[0]])
    joints={rig['nodes'][node]['name']:i for i,node in enumerate(rig['skins'][0]['joints'])}
    host_positions=[Vector(v.position) for v in host_vertices]
    host_bvh=BVHTree.FromPolygons(host_positions,host_triangles,all_triangles=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(args.donor))
    donor=max((o for o in bpy.context.scene.objects if o.type=='MESH'),key=lambda o:len(o.data.vertices))
    # One uniform fit preserves the donor's ribcage / waist / hip proportions.
    # Only the shoulder outlet is lowered to meet the host's horizontal rest arms.
    points=[]
    for v in donor.data.vertices:
        w=donor.matrix_world@v.co
        x,y,z=(w.x-.005)*1.65,w.z*1.65-.2075,-w.y*1.65
        y-=.045*smooth(.12,.22,abs(x))*smooth(1.10,1.20,y)
        points.append((x,y,z))
    points,arm_profiles=fit_arms(points)
    for v,p in zip(donor.data.vertices,points):
        v.co=p
    donor.matrix_world.identity()
    bm=bmesh.new();bm.from_mesh(donor.data)
    bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=1e-6)
    clip(bm,1.365,.60,.53,True)
    bmesh.ops.holes_fill(bm,edges=[e for e in bm.edges if e.is_boundary],sides=0)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    bm.to_mesh(donor.data);bm.free()
    bpy.context.view_layer.objects.active=donor
    for o in bpy.context.selected_objects:o.select_set(False)
    donor.select_set(True)
    modifier=donor.modifiers.new('Clean torso shell','REMESH');modifier.mode='VOXEL';modifier.voxel_size=.003
    modifier.use_smooth_shade=True
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    modifier=donor.modifiers.new('Relax scan detail','SMOOTH');modifier.factor=.45;modifier.iterations=12
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    modifier=donor.modifiers.new('Torso topology','DECIMATE');modifier.ratio=min(1,14000/max(1,len(donor.data.polygons)))
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    bm=bmesh.new();bm.from_mesh(donor.data);largest_component(bm)
    clip(bm,1.32,.50,.62,True)
    region=bm.verts.layers.int.new('source_region')
    donor_loops=identify(boundary_loops(bm),1.32,.50,.62)
    print('Donor torso',len(bm.verts),'vertices',len(bm.faces),'faces; joins', {k:len(v) for k,v in donor_loops.items()},flush=True)

    host_mesh=bpy.data.meshes.new('Host outside torso');host_mesh.from_pydata(host_positions,[],host_triangles)
    outer=bmesh.new();outer.from_mesh(host_mesh)
    bmesh.ops.remove_doubles(outer,verts=list(outer.verts),dist=1e-6)
    clip(outer,1.35,.565,.58,False)
    host_loops=identify(boundary_loops(outer,[(1,1.35),(1,.58),(0,.565),(0,-.565)]),1.35,.565,.58)
    for v in bm.verts:v[region]=1
    remap={v:bm.verts.new(v.co) for v in outer.verts}
    for face in outer.faces:bm.faces.new(tuple(remap[v] for v in face.verts))
    for name,donor_loop in donor_loops.items():
        a=ordered(donor_loop,name);b=ordered([remap[v] for v in host_loops[name]],name)
        count=max(len(a),len(b))
        prev=a
        for fraction in (.33,.67):
            ring=[]
            for i in range(count):
                angle=2*math.pi*i/count
                p=ring_sample(a,angle).lerp(ring_sample(b,angle),fraction)
                v=bm.verts.new(p);v[region]=2;ring.append((angle,v))
            bridge(bm,prev,ring);prev=ring
        bridge(bm,prev,b)
    outer.free()
    if any(e.is_boundary and any(v[region] for v in e.verts) for e in bm.edges):
        raise RuntimeError('Unclosed torso graft seam')
    # Split palette transitions exactly, rather than interpolating between dyes.
    for y in (.91,1.015,1.29):bisect(bm,(0,y,0),(0,1,0))
    for x in (-.29,.29):bisect(bm,(x,0,0),(1,0,0))
    bmesh.ops.triangulate(bm,faces=list(bm.faces))
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces));bm.normal_update()

    def attributes(p):
        point,normal,index,distance=host_bvh.find_nearest(p)
        if index is None:raise RuntimeError('Host binding missing')
        tri=host_triangles[index];a,b,c=[host_positions[i] for i in tri]
        weights=barycentric_transform(point,a,b,c,Vector((1,0,0)),Vector((0,1,0)),Vector((0,0,1)))
        skin=defaultdict(float)
        if not all(math.isfinite(w) for w in weights) or sum(max(0,w) for w in weights)<1e-6:
            nearest=min(tri,key=lambda i:(host_positions[i]-point).length_squared)
            skin.update(host_vertices[nearest].skin)
        else:
            for vertex,w in zip((host_vertices[i] for i in tri),weights):
                for j,value in vertex.skin.items():skin[j]+=max(0,w)*value
        # Nearest-surface transfer from the thick old arm can select different
        # skeleton branches on adjacent sides of the thinner donor elbow.
        # Use a continuous axial blend there, fading back to transferred
        # shoulder and hand weights at each attachment.
        u=abs(p.x)
        amount=(smooth(.15,.24,u)*(1-smooth(.49,.565,u))*smooth(1.08,1.14,p.y)
                *(1-smooth(1.26,1.31,p.y)))
        if amount:
            side='Left' if p.x<0 else 'Right'
            elbow=smooth(.35,.43,u)
            for j in skin:skin[j]*=1-amount
            skin[joints[side+'UpperArm']]+=amount*(1-elbow)
            skin[joints[side+'LowerArm']]+=amount*elbow
        return skin_weights(skin),host_vertices[tri[0]].uv

    attribute_cache={v:attributes(v.co) for v in bm.verts}
    vertices=[];triangles=[];lookup={}
    for face in bm.faces:
        center=face.calc_center_median()
        transplanted=any(v[region] for v in face.verts)
        skin_surface=(center.y>1.29 or .91<center.y<1.015 or
                      (abs(center.x)>.29 and center.y>1.10))
        palette=(.03125,.0625) if skin_surface else ((.09375,.0625) if center.y>1.015 else (.21875,.0625))
        if not transplanted:
            palette=attributes(center)[1]
        tri=[]
        for v in face.verts:
            skin,uv=attribute_cache[v]
            uv=palette
            key=(v,uv)
            if key not in lookup:
                lookup[key]=len(vertices)
                vertices.append(Vertex(tuple(v.co),tuple(v.normal),uv,skin))
            tri.append(lookup[key])
        triangles.append(tuple(tri))
    args.out.parent.mkdir(parents=True,exist_ok=True)
    write_part(args.out,vertices,triangles)
    metadata=dict(source=args.donor.name,source_sha256=hashlib.sha256(args.donor.read_bytes()).hexdigest(),
                  host_sha256=hashlib.sha256(args.host.read_bytes()).hexdigest(),scale=1.65,
                  translation=[-.005*1.65,-.2075,0],host_joins=dict(neck=1.35,arm=.565,leg=.58),
                  donor_joins=dict(neck=1.32,arm=.50,leg=.62),vertices=len(vertices),triangles=len(triangles),
                  arm_registration=dict(stations=[.24,.28,.32,.36,.40,.44,.48,.52],
                                        source_centers=arm_profiles,target_center=[1.185,0],wrist_extension=.05,
                                        radial_scale=1.12,elbow_blend=[.35,.43]),
                  description='Donor torso and arms joined to host neck, wrists and thighs. Neutral chest size 60%.')
    args.out.with_suffix('.json').write_text(json.dumps(metadata,indent=2)+'\n')
    print('Wrote',args.out,len(vertices),'vertices',len(triangles),'triangles',flush=True)
    bm.free()


if __name__=='__main__':main()
