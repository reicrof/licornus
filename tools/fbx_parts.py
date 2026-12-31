"""Opaque, UV-mapped FBX parts for legacy assets. Requires ufbx 0.0.13 at import time."""
from math import hypot


def transform(matrix, v):
    return tuple(sum(x*y for x, y in zip(row, (*v, 1))) for row in zip(*matrix))


def triangle_normal(a, b, c):
    u, v, w = (x-y for x, y in zip(b, a))
    x, y, z = (t-s for t, s in zip(c, a))
    n = v*z-w*y, w*x-u*z, u*y-v*x
    return tuple(t/max(1e-9, hypot(*n)) for t in n)


def add_uv_mesh(lib, name, mesh, points, texture, poses=None, smooth=False):
    """Split UV seams and hard edges, preserving the same split for each sampled pose."""
    vertex, uv, faces, normals, index = [], [], [], [], {}
    tex = mesh.vertex_uv
    for face in mesh.faces:
        for k in range(1, face.num_indices-1):
            corners = [face.index_begin+i for i in (0, k, k+1)]
            normal = triangle_normal(*(points[mesh.vertex_indices[i]] for i in corners))
            tri = []
            for i in corners:
                v = mesh.vertex_indices[i]
                u = tex.values[tex.indices[i]]
                key = v, u.x, u.y, None if smooth else normal
                if key not in index:
                    index[key] = len(vertex)
                    vertex.append(v)
                    uv.append((u.x, 1-u.y))
                    normals.append([0., 0., 0.])
                j = index[key]
                tri.append(j)
                for d, value in enumerate(normal):
                    normals[j][d] += value
            faces.append(tri)
    unit = [tuple(x/max(1e-9, hypot(*n)) for x in n) for n in normals]
    lib.add(name, [points[i] for i in vertex], unit, faces, uv=uv, png=texture)
    if poses:
        lib.shape_keys(name, {key: [tuple(a-b for a, b in zip(p[i], points[i])) for i in vertex]
                              for key, p in poses.items()})
