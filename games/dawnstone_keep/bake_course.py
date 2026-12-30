"""Convert the saved Dawnstone courtyard into opaque Fieldwork part batches."""
from collections import defaultdict
from pathlib import Path
import re
from parts import unity_mesh
from math import atan2
from tempfile import TemporaryDirectory
import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector


def scene_objects(scene):
    # Read only object transforms and the primitive prefab overrides. No Unity scripts execute.
    chunks = re.split(r'^--- !u!\d+ &(-?\d+).*\n', scene.read_text(), flags=re.M)
    objects = dict(zip(chunks[1::2], chunks[2::2]))
    graph = {}
    for key, data in objects.items():
        if data.startswith("Transform:") and "m_LocalPosition:" in data:
            def values(field):
                raw = re.search(field + r': \{([^}]+)', data)[1]
                return [float(s.split(':')[1]) for s in raw.split(',')]
            parent = str(int(values('m_Father')[0]))
            owner = objects[str(int(values('m_GameObject')[0]))]
            name = re.search(r'  m_Name: (.*)', owner)[1]
            x,y,z,w = values('m_LocalRotation')
            transform = Matrix.LocRotScale(Vector(values('m_LocalPosition')),Quaternion((w,x,y,z)),Vector(values('m_LocalScale')))
            graph[key] = name, parent, transform
        elif data.startswith('PrefabInstance:'):
            overrides = dict(re.findall(r'propertyPath: (.*)\n      value: (.*)', data))
            name = overrides.get('m_Name')
            if name in ('Finish tile','Wall the guard faces','Fence post','Track','Boundary','Start line'):
                def vector(field):
                    return Vector([float(overrides['m_Local'+field+'.'+i]) for i in 'xyz'])
                yield name, Matrix.LocRotScale(vector('Position'),None,vector('Scale'))
    for name, parent, transform in graph.values():
        while parent in graph:
            _, parent, local = graph[parent]
            transform = local @ transform
        yield name, transform


def architecture(obj):
    # Kenney's OBJ files have independent position, normal and texture indices.
    streams = {'v':[], 'vt':[], 'vn':[]}
    for row in obj.read_text().splitlines():
        fields = row.split()
        if not fields:
            continue
        if fields[0] in streams:
            streams[fields[0]].append(tuple(map(float, fields[1:3 if fields[0]=='vt' else 4])))
        elif fields[0]=='usemtl':
            material=fields[1]
        elif fields[0]=='f':
            poly=[]
            for desc in fields[1:]:
                p,t,n = [int(i)-1 for i in desc.split('/')]
                poly.append((streams['v'][p],streams['vn'][n],streams['vt'][t]))
            for i in range(2,len(poly)):
                yield material, (poly[0],poly[i-1],poly[i])


def bake(lib, root, output):
    folder=root/'Assets/MiniGames/ToadLight'
    objects=list(scene_objects(folder/'Modes/DawnstoneKeep/Scenes/ToadLight.unity'))
    art=folder/'Shared/Art/Courtyard'
    tex=art/'Textures'
    model=art/'Models'
    temp=TemporaryDirectory()
    def texture(name,pixels):
        # Bake the static material response in linear color. Lighting stays dynamic.
        h,w,_=pixels.shape
        image=bpy.data.images.new(name,w,h,alpha=False,float_buffer=True)
        image.pixels.foreach_set(pixels.astype(np.float32).ravel())
        image.file_format='PNG'
        image.filepath_raw=str(Path(temp.name)/(name+'.png'))
        image.save()
        return Path(image.filepath_raw)

    def stone_map(name,lift,tint):
        image=bpy.data.images.load(str(tex/(name+'.png')))
        source=np.array(image.pixels[:]).reshape((-1,image.size[0],4))
        gray=source[:,:,:3] @ np.array([.2126,.7152,.0722])
        source[:,:,:3]=(gray[:,:,None]*(1-lift)+lift)*np.array(tint)
        return texture(name,source)

    stone=stone_map('stone',.15,[1.18,1.2,1.22])
    rock=stone_map('rock',.48,[.98,.98,1])
    rng=np.random.default_rng(821)
    sand=np.ones((512,512,4),np.float32)
    sand[:,:,:3]=np.array([.98,.907,.568])*rng.uniform(.86,1.04,(512,512,1))
    ground=texture('sand',sand)
    batches=defaultdict(lambda:([],[],[],[]))

    def triangle(part, png, points, normal=None, uv=None, color=0xffffff, tile=3):
        p,n,ix,coords=batches[part,png,color]
        pts=list(map(Vector,points))
        face=(pts[1]-pts[0]).cross(pts[2]-pts[0]).normalized()
        normals=list(map(Vector,normal)) if normal else [face]*3
        a=len(p)
        ix.append((a,a+1,a+2) if face.dot(normals[0])>=0 else (a,a+2,a+1))
        p.extend(pts)
        n.extend(normals)
        if uv is None:
            axis=max(range(3),key=lambda k:abs(face[k]))
            u,v=[(2,1),(0,2),(0,1)][axis]
            uv=[(q[u]/tile,-q[v]/tile) for q in pts]
        coords.extend(uv)

    def convert(point):
        x,y,z=point
        return (x,y,-z)

    for name,mat in objects:
        pos=mat.translation
        if name in ('tower','tower-top','roof'):
            for material,tri in architecture(model/(name+'.obj')):
                suffix={'stones':'cobblestone','bricks':'cobblestoneAlternative'}.get(material,material)
                png=model/'Textures'/(suffix+'.png')
                points=[convert(mat @ Vector(p)) for p,n,uv in tri]
                rotation=mat.to_3x3().inverted().transposed()
                normals=[convert((rotation @ Vector(n)).normalized()) for p,n,uv in tri]
                triangle('courtyard',png,points,normals,[(u,1-v) for p,n,(u,v) in tri])
            continue
        if name=='Blue courtyard banner':
            x,y,z=convert(pos)
            pts=[(x-1.5,y-2.5,z+.02),(x+1.5,y-2.5,z+.02),(x+1.5,y+2.5,z+.02),(x-1.5,y+2.5,z+.02)]
            uv=[(0,1),(1,1),(1,0),(0,0)]
            for tri in [(0,1,2),(0,2,3)]:
                triangle('courtyard',tex/'banner.png',[pts[i] for i in tri],uv=[uv[i] for i in tri])
            continue
        if name not in ('Battlement','Coping cap','Rear coping','Keep','Track','Boundary','Finish tile',
                        'Fence post','Start line','Wall the guard faces','Grass verge','Worn dirt border'):
            continue
        png,color,tile = stone,0xffffff,3
        if name=='Track':
            png,tile=ground,28
        elif name in ('Finish tile','Start line'):
            dark=(round((pos.x+30.10645)/.9870968)+int(pos.z>110))%2
            png,color=None,0x27252d if dark and name=='Finish tile' else 0xfffbea
        elif name=='Grass verge':
            png,color=tex/'grass.png',0x9ac665
        elif name=='Worn dirt border':
            png=tex/'dirt.png'
        elif name in ('Coping cap','Rear coping','Boundary'):
            color=0xd6d7dc
        corners=[convert(mat @ Vector((x,y,z))) for y in (-.5,.5)
                 for x,z in [(-.5,.5),(.5,.5),(.5,-.5),(-.5,-.5)]]
        for a,b,c,d in [(0,1,2,3),(4,7,6,5),(0,4,5,1),(1,5,6,2),(2,6,7,3),(3,7,4,0)]:
            for tri in ((a,b,c),(a,c,d)):
                triangle('courtyard',png,[corners[k] for k in tri],color=color,tile=tile)

    for name,key,scale,texture_file in [('Trip rock','stone',(2,1.05,1.7),rock),
                                       ('Cover wall','cover',(1,1,.14),stone)]:
        vertices, triangles = unity_mesh(art/'Meshes'/(name+'.asset'))
        for indices in triangles:
            tri = [vertices[i] for i in indices]
            points=[(x*scale[0],(y+(.5 if key=='cover' else 0))*scale[1],-z*scale[2]) for x,y,z,*n in tri]
            normals=[Vector((x/scale[0],y/scale[1],-z/scale[2])).normalized() for *p,x,y,z in tri]
            triangle(key,texture_file,points,normals,tile=.55 if key=='stone' else .80)

    # Bake each source LOD once. Approximate alpha cutouts with small opaque
    # triangles so leaves preserve their silhouette in both depth and shadow passes.
    base=root/'Assets/Polytope Studio/Lowpoly_Environments/Sources/Meshes'
    plants=[('Trees/PT_Generic_Tree_01_green','oak',['PT_Tree_Trunk_01','PT_Generic_Tree_Leaves_01']),
            ('Flowers/PT_Poppy_02','poppy',['PT_Poppy_01']),('Plants/PT_Grass_01','grass',['PT_Grass_01'])]
    rows=[]
    for path,key,textures in plants:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=str(base/(path+'.fbx')))
        obj=next(o for o in bpy.data.objects if o.type=='MESH' and o.name.endswith('LOD2'))
        mesh=obj.data
        mesh.calc_loop_triangles()
        normal=obj.matrix_world.to_3x3().inverted().transposed()
        for index,file in enumerate(textures):
            png=tex/(file+'.png')
            image=bpy.data.images.load(str(png))
            alpha=np.array(image.pixels[:]).reshape((-1,image.size[0],4))[:,:,3]
            height,width=alpha.shape
            def cut(points,depth):
                u,v=sum(t[6] for t in points)/3,sum(t[7] for t in points)/3
                if depth:
                    a,b,c=points
                    ab,bc,ca=(a+b)*.5,(b+c)*.5,(c+a)*.5
                    for t in ((a,ab,ca),(ab,b,bc),(ca,bc,c),(ab,bc,ca)):
                        cut(t,depth-1)
                elif alpha[int((1-v)*height)%height,int(u*width)%width]>.39:
                    triangle(key,png,[q[:3] for q in points],[q[3:6] for q in points],[q[6:8] for q in points])
            for tri in mesh.loop_triangles:
                if tri.material_index!=index: continue
                data=[]
                for loop in tri.loops:
                    vert=mesh.vertices[mesh.loops[loop].vertex_index]
                    p=obj.matrix_world @ vert.co
                    n=(normal @ vert.normal).normalized()
                    u,v=mesh.uv_layers.active.data[loop].uv
                    data.append(np.array((p.x,p.z,-p.y,n.x,n.z,-n.y,u,1-v)))
                cut(data,0 if not index and key=='oak' else (1 if key=='oak' else 3))
        for name,mat in objects:
            if name!=obj.name: continue
            x,y,z=convert(mat.translation)
            v=mat.to_quaternion() @ Vector((0,0,1))
            rows.append('    {"%s", %.5ff, %.5ff, %.5ff, %.5ff, %.5ff},' %
                        (key,x,y,z,-atan2(v.x,v.z),mat.to_scale().x))
    assert len(rows)==72
    (output/'garden.inc').write_text('// Saved courtyard transforms, generated by export.py\n'+'\n'.join(rows)+'\n')
    for (name,png,color),(p,n,ix,uv) in batches.items():
        if p: lib.add(name,p,n,ix,color,uv=uv,png=png)
    temp.cleanup()
