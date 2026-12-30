"""Local, seam-conforming refinement of Licornus wardrobe streams."""
from collections import defaultdict
from dataclasses import dataclass
import math
import struct

VERTEX = struct.Struct('<8f4B4f')


def add(a, b):
    return tuple(x+y for x, y in zip(a, b))


def sub(a, b):
    return tuple(x-y for x, y in zip(a, b))


def mul(a, s):
    return tuple(x*s for x in a)


def dot(a, b):
    return sum(x*y for x, y in zip(a, b))


def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


def unit(a):
    length = math.sqrt(dot(a, a))
    return mul(a, 1/length) if length > 1e-12 else (0, 0, 1)


def key(p):
    return tuple(round(v, 6) for v in p)


def skin_weights(weights):
    items = sorted(((j, w) for j, w in weights.items() if w > 0), key=lambda v: (-v[1], v[0]))[:4]
    total = sum(w for _, w in items)
    if total <= 0:
        raise ValueError('Empty vertex skin')
    return dict((j, w/total) for j, w in items)


@dataclass
class Vertex:
    position: tuple
    normal: tuple
    uv: tuple
    skin: dict


def read_part(path):
    data = path.read_bytes()
    count, indices = struct.unpack_from('<II', data)
    if len(data) != 8+VERTEX.size*count+4*indices or indices % 3:
        raise ValueError('Invalid wardrobe stream')
    vertices = []
    for i in range(count):
        row = VERTEX.unpack_from(data, 8+VERTEX.size*i)
        skin = defaultdict(float)
        for j, w in zip(row[8:12], row[12:]):
            skin[j] += w
        vertices.append(Vertex(row[:3], row[3:6], row[6:8], dict(skin)))
    triangles = list(struct.iter_unpack('<3I', data[8+VERTEX.size*count:]))
    if any(max(t) >= count for t in triangles):
        raise ValueError('Invalid wardrobe triangle')
    return vertices, triangles


def write_part(path, vertices, triangles):
    data = bytearray(struct.pack('<II', len(vertices), 3*len(triangles)))
    for v in vertices:
        skin = list(skin_weights(v.skin).items())
        skin += [(0, 0)]*(4-len(skin))
        values = (*v.position, *v.normal, *v.uv, *[j for j, _ in skin], *[w for _, w in skin])
        if not all(math.isfinite(x) for x in values):
            raise ValueError('Non-finite wardrobe vertex')
        data += VERTEX.pack(*values)
    for triangle in triangles:
        data += struct.pack('<3I', *triangle)
    path.write_bytes(data)


def close_small_holes(vertices, triangles, region, perimeter_limit=.35):
    """Back small closed garment openings before applying a large deformation."""
    vertices, triangles = list(vertices), list(triangles)
    edges = defaultdict(list)
    for tri in triangles:
        for a, b in zip(tri, tri[1:]+tri[:1]):
            edges[tuple(sorted((key(vertices[a].position), key(vertices[b].position))))].append((a, b))
    boundary = [pair[0] for pair in edges.values() if len(pair) == 1]
    neighbors = defaultdict(set)
    for a, b in boundary:
        ka, kb = key(vertices[a].position), key(vertices[b].position)
        neighbors[ka].add(kb)
        neighbors[kb].add(ka)
    visited, patched = set(), 0
    for start in neighbors:
        if start in visited:
            continue
        component, pending = set(), [start]
        while pending:
            p = pending.pop()
            if p not in component:
                component.add(p)
                pending.extend(neighbors[p]-component)
        visited.update(component)
        if not all(region(p) and len(neighbors[p]) == 2 for p in component):
            continue
        loop = [(a, b) for a, b in boundary if key(vertices[a].position) in component]
        if sum(math.dist(vertices[a].position, vertices[b].position) for a, b in loop) > perimeter_limit:
            continue
        samples = [vertices[a] for a, _ in loop]
        center = tuple(sum(v.position[d] for v in samples)/len(samples) for d in range(3))
        normal = unit(tuple(sum(v.normal[d] for v in samples) for d in range(3)))
        uv = tuple(sum(v.uv[d] for v in samples)/len(samples) for d in range(2))
        if any(math.dist(v.uv, uv) > 1e-5 for v in samples):
            continue  # A patch must not interpolate between palette materials.
        weights = defaultdict(float)
        for v in samples:
            for j, w in v.skin.items():
                weights[j] += w/len(samples)
        index = len(vertices)
        vertices.append(Vertex(center, normal, uv, skin_weights(weights)))
        triangles.extend((a, index, b) for a, b in loop)
        patched += 1
    return vertices, triangles, patched


def refine(vertices, triangles, region, edge_length=.012, passes=3):
    """Split marked edges on BOTH adjacent faces, including duplicated UV seams.

    Curved midpoints use shared geometric normals; attributes remain separate
    across material/UV seams. Transition triangles never leave T-junctions.
    """
    vertices = list(vertices)
    for _ in range(passes):
        normals = defaultdict(lambda: (0, 0, 0))
        for v in vertices:
            normals[key(v.position)] = add(normals[key(v.position)], v.normal)
        normals = {k: unit(n) for k, n in normals.items()}
        def edge(a, b):
            return tuple(sorted((key(vertices[a].position), key(vertices[b].position))))
        marked = set()
        for tri in triangles:
            center = mul(add(add(vertices[tri[0]].position, vertices[tri[1]].position),
                             vertices[tri[2]].position), 1/3)
            if not (region(center) or any(region(vertices[j].position) for j in tri)):
                continue
            for a, b in zip(tri, tri[1:]+tri[:1]):
                if math.dist(vertices[a].position, vertices[b].position) > edge_length:
                    marked.add(edge(a, b))
        if not marked:
            break
        geometric, attributes = {}, {}
        def midpoint(a, b):
            ids = tuple(sorted((a, b)))
            if ids in attributes:
                return attributes[ids]
            va, vb = vertices[a], vertices[b]
            e = edge(a, b)
            if e not in geometric:
                delta = sub(vb.position, va.position)
                na, nb = normals[key(va.position)], normals[key(vb.position)]
                bend = mul(sub(mul(nb, dot(delta, nb)), mul(na, dot(delta, na))), .125)
                # Keep genuine creases straight rather than rounding across them.
                if dot(na, nb) < .5:
                    bend = (0, 0, 0)
                geometric[e] = add(mul(add(va.position, vb.position), .5), bend)
            weights = defaultdict(float)
            for v in (va, vb):
                for j, w in v.skin.items():
                    weights[j] += .5*w
            attributes[ids] = len(vertices)
            vertices.append(Vertex(geometric[e], unit(add(va.normal, vb.normal)),
                                   mul(add(va.uv, vb.uv), .5), skin_weights(weights)))
            return attributes[ids]
        refined = []
        for a, b, c in triangles:
            flags = [edge(a, b) in marked, edge(b, c) in marked, edge(c, a) in marked]
            n = sum(flags)
            if n == 0:
                refined.append((a, b, c))
            elif n == 3:
                ab, bc, ca = midpoint(a, b), midpoint(b, c), midpoint(c, a)
                refined.extend(((a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca)))
            else:
                # Rotate to put the only split/unsplit edge at a-b.
                target = n == 1
                while flags[0] != target:
                    a, b, c = b, c, a
                    flags = flags[1:]+flags[:1]
                if n == 1:
                    ab = midpoint(a, b)
                    refined.extend(((a, ab, c), (ab, b, c)))
                else:
                    bc, ca = midpoint(b, c), midpoint(c, a)
                    refined.extend(((c, ca, bc), (a, b, bc), (a, bc, ca)))
        triangles = refined
    return vertices, triangles


def surface_normals(vertices, triangles, selected, reference_vertices=None):
    """Refresh the reshaped region, sharing smooth normals across palette seams."""
    sums = defaultdict(lambda: (0, 0, 0))
    for tri in triangles:
        points = [vertices[i].position for i in tri]
        face = cross(sub(points[1], points[0]), sub(points[2], points[0]))
        if dot(face, face) < 1e-20:
            continue
        face = unit(face)
        # Imported wardrobe winding and authored normals can use opposite signs.
        # Preserve the authored winding convention through large shape edits.
        # Comparing a rotated face to its old normal can flip only some faces
        # near a curved attachment, creating alternating lighting triangles.
        source = reference_vertices if reference_vertices is not None else vertices
        reference = add(add(source[tri[0]].normal, source[tri[1]].normal), source[tri[2]].normal)
        orientation = face
        if reference_vertices is not None:
            p = [source[i].position for i in tri]
            orientation = cross(sub(p[1], p[0]), sub(p[2], p[0]))
        if dot(orientation, reference) < 0:
            face = mul(face, -1)
        for corner, i in enumerate(tri):
            a, b = sub(points[(corner+1)%3], points[corner]), sub(points[(corner+2)%3], points[corner])
            angle = math.acos(max(-1, min(1, dot(unit(a), unit(b)))))
            sums[key(points[corner])] = add(sums[key(points[corner])], mul(face, angle))
    for i, v in enumerate(vertices):
        if selected[i] and key(v.position) in sums:
            v.normal = unit(sums[key(v.position)])
