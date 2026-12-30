"""Conforming local refinement must preserve seams, coverage and skin attributes."""
from collections import Counter
from pathlib import Path
import math
import struct
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from secondary_mesh import Vertex, key, read_part, write_part, refine, surface_normals, close_small_holes

points = [(0,0,0), (1,0,0), (1,1,0), (0,1,0), (0,0,0), (1,1,0)]
vertices = [Vertex(p, (0,0,1), (.1 if i < 3 else .2, .1), {0: .3, 1: .7})
            for i, p in enumerate(points)]
triangles = [(0,1,2), (4,5,3)]  # Deliberately duplicated vertices at a palette seam.
v, t = refine(vertices, triangles, lambda p: p[0] < .25, .3, 3)
assert len(v) > len(vertices) and len(t) > len(triangles)
edges = Counter()
area = 0
for tri in t:
    a, b, c = [v[i].position for i in tri]
    signed = ((b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]))/2
    assert signed > 0
    area += signed
    assert len({v[i].uv for i in tri}) == 1, 'Interpolated across palette seam'
    for i, j in zip(tri, tri[1:]+tri[:1]):
        edges[tuple(sorted((key(v[i].position), key(v[j].position))))] += 1
assert abs(area-1) < 1e-6
for (a, b), count in edges.items():
    assert count in (1, 2)
    if count == 1:
        assert any(abs(a[axis]-edge) < 1e-6 and abs(b[axis]-edge) < 1e-6
                   for axis in (0, 1) for edge in (0, 1)), 'Crack or T-junction'
surface_normals(v, t, [True]*len(v))
with tempfile.TemporaryDirectory(prefix='licornus-secondary-mesh-') as folder:
    path = Path(folder)/'roundtrip.part'
    write_part(path, v, t)
    restored, faces = read_part(path)
    assert faces == t and len(restored) == len(v)
    for vertex in restored:
        assert abs(sum(vertex.skin.values())-1) < 1e-6
        assert abs(math.dist(vertex.normal, (0,0,0))-1) < 1e-6
        assert set(vertex.skin).issubset({0, 1})
unchanged, faces = refine(vertices, triangles, lambda p: False)
assert unchanged == vertices and faces == triangles
# A garment opening is backed without closing the outer silhouette boundary.
ring = [(-1,-1,0), (1,-1,0), (1,1,0), (-1,1,0),
        (-.2,-.2,0), (.2,-.2,0), (.2,.2,0), (-.2,.2,0)]
v = [Vertex(p, (0,0,1), (.1,.1), {0: 1}) for p in ring]
t = []
for i in range(4):
    j = (i+1)%4
    t.extend(((i,j,4+j), (i,4+j,4+i)))
v, t, patches = close_small_holes(v, t, lambda p: abs(p[0]) < .3 and abs(p[1]) < .3, 2)
assert patches == 1
edges = Counter(tuple(sorted((key(v[a].position), key(v[b].position))))
                for tri in t for a,b in zip(tri,tri[1:]+tri[:1]))
assert sum(count == 1 for count in edges.values()) == 4
assert all(count <= 2 for count in edges.values())
# A curved surface can rotate beyond its old normal. Preserve its original
# winding convention instead of independently flipping each new face.
for sign in (-1, 1):
    source = [Vertex(p, (0,0,sign), (.1,.1), {0: 1})
              for p in ((0,0,0), (1,0,0), (0,1,0))]
    angle = math.radians(120)
    rotated = [Vertex((p.position[0], p.position[1]*math.cos(angle),
                       p.position[1]*math.sin(angle)), p.normal, p.uv, p.skin)
               for p in source]
    surface_normals(rotated, [(0,1,2)], [True]*3, source)
    expected = (0, -sign*math.sin(angle), sign*math.cos(angle))
    assert all(math.dist(v.normal, expected) < 1e-6 for v in rotated)
print('PASS  Rotated shape normals preserve authored winding')
print('PASS  Local refinement: seam conformity, opening backing, winding, coverage, normals and skin attributes')
