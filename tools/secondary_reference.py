"""Bake supplied GLB torso contours. Run with background Blender.

blender -b --python tools/secondary_reference.py -- --medium med.glb --large large.glb
The source assets are read only; only the compact contour atlas is retained.
"""
import argparse
import hashlib
import json
import sys
from pathlib import Path

import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree


def extract(path, name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(path))
    obj = max((o for o in bpy.context.scene.objects if o.type == 'MESH'),
              key=lambda o: len(o.data.vertices))
    if name == 'large':
        origin = Vector((.025, .86, -.07))
        right = Vector((1, 0, -.23)).normalized()
        up = Vector((0, 1, -.45))
        up = (up-right*up.dot(right)).normalized()
        forward = right.cross(up).normalized()
        bounds = [-.18, .075, -.18, .18]
    else:
        origin = Vector((.005, 0, 0))
        right, up, forward = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
        bounds = [0, .095, .755, .90]
    points = []
    for v in obj.data.vertices:
        w = obj.matrix_world@v.co
        p = Vector((w.x, w.z, -w.y))-origin
        points.append((p.dot(right), p.dot(up), p.dot(forward)))
    bvh = BVHTree.FromPolygons(points, [p.vertices[:] for p in obj.data.polygons], all_triangles=True)

    def hit(x, y):
        p, _, _, _ = bvh.ray_cast(Vector((x, y, 2)), Vector((0, 0, -1)), 4)
        return p.z if p is not None else None

    def surface(x, y):
        values = [hit(x, y)]
        if name == 'medium':
            values.append(hit(-x, y))
        values = [v for v in values if v is not None and v > 0]
        return sum(values)/len(values) if values else 0

    nx, ny = 65, 81
    x0, x1, y0, y1 = bounds
    surfaces = []
    for j in range(ny):
        y = y0+(y1-y0)*j/(ny-1)
        raw = []
        for i in range(nx):
            x = x0+(x1-x0)*i/(nx-1)
            raw.append(surface(x, y))
        surfaces.append(raw)
    # Remove seams and fabric wrinkle detail while retaining the donor silhouette.
    for _ in range(120):
        surfaces = [[sum(surfaces[max(0,min(ny-1,j+dy))][max(0,min(nx-1,i+dx))]*w
                         for dx,dy,w in ((0,0,4),(-1,0,1),(1,0,1),(0,-1,1),(0,1,1)))/8
                     for i in range(nx)] for j in range(ny)]
    return dict(source=path.name, sha256=hashlib.sha256(path.read_bytes()).hexdigest(),
                origin=list(origin), right=list(right), up=list(up), forward=list(forward),
                bounds=bounds, width=nx, height=ny,
                surface=[[round(v,7) for v in row] for row in surfaces])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--medium', type=Path, required=True)
    parser.add_argument('--large', type=Path, required=True)
    parser.add_argument('--out', type=Path, default=Path(__file__).with_name('secondary_chest_reference.json'))
    args = parser.parse_args(sys.argv[sys.argv.index('--')+1:])
    data = dict(version=1, description='Torso-normalized garment contours from the user-supplied GLBs. '
                'Medium: symmetric front chest. Large: isolated unobstructed cup, mirrored on the host.')
    for name,path in [('medium',args.medium),('large',args.large)]:
        data[name] = extract(path, name)
        print(name, 'peak surface depth', max(map(max, data[name]['surface'])), flush=True)
    args.out.write_text(json.dumps(data, separators=(',', ':'))+'\n')


if __name__ == '__main__':
    main()
