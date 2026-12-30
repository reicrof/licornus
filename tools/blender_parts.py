"""Flatten opaque Blender scenes into named Licornus props. Run with Blender -b."""
from collections import defaultdict
import bpy


def clean_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def read_scene(path):
    clean_scene()
    if path.suffix.lower() == '.fbx':
        bpy.ops.import_scene.fbx(filepath=str(path))
    elif path.suffix.lower() == '.obj':
        bpy.ops.wm.obj_import(filepath=str(path))
    else:
        bpy.ops.import_scene.gltf(filepath=str(path))
    return [obj for obj in bpy.context.scene.objects if obj.type == 'MESH']


def y_up(point):
    return point.x, point.z, -point.y


def add_scene(lib, objects, name, scale=1, offset=(0,0,0), rough=.82):
    """Bake hierarchy transforms and normals and group faces by material color.

    A Fieldwork part has at most 16 primitives. Split only at material boundaries.
    """
    groups = defaultdict(lambda: ([], [], [], {}))
    for obj in sorted(objects, key=lambda o: o.name):
        mesh = obj.data
        mesh.calc_loop_triangles()
        world = obj.matrix_world
        normal = world.to_3x3().inverted_safe().transposed()
        mirror = world.to_3x3().determinant() < 0
        for tri in mesh.loop_triangles:
            mat = mesh.materials[tri.material_index] if mesh.materials else None
            color = mat.diffuse_color[:3] if mat else (1, 1, 1)
            rgb = sum(round(min(1, max(0, f))**(1/2.2)*255) << (16-8*k)
                      for k, f in enumerate(color))
            points, normals, faces, indices = groups[rgb]
            face = []
            for i in tri.vertices:
                v = mesh.vertices[i]
                n = y_up((normal @ (v.normal if tri.use_smooth else tri.normal)).normalized())
                # FBX import can differ in the final bits of smooth normals.
                n = tuple(round(a, 5) + 0.0 for a in n)
                p = tuple(scale*a+b for a, b in zip(y_up(world @ v.co),offset))
                if (p, n) not in indices:
                    indices[(p, n)] = len(points)
                    points.append(p)
                    normals.append(n)
                face.append(indices[(p, n)])
            faces.append(face[::-1] if mirror else face)
    names = []
    for k, (color, (points,normals,faces,_)) in enumerate(sorted(groups.items())):
        if k % 16 == 0:
            names.append(name if not k else name+str(k//16+1))
        lib.add(names[-1],points,normals,faces,color,rough=rough)
    return names
