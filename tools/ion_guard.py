"""Bake the user-supplied split guard contours on the Licornus humanoid.
Run with the GameJam2026 project directory, after regenerating the shared rig.
"""
from math import sin, cos, radians
from pathlib import Path
import re
import struct
import sys
from motion import sub, cross, unit

root = Path(__file__).resolve().parents[1]
characters = root / 'assets/characters'


def guard(project):
    source = next((project/'Assets/MiniGames/Ultimatron').rglob('UltimatronSplitGuard.cs')).read_text()
    head = (characters/'head0.part').read_bytes()[40]
    vertices, indices = [], []

    def contour(name, dims):
        body = source.split('[] '+name+' = {')[1].split('};')[0]
        values = [tuple(map(float, line.replace('f', '').split(',')))
                  for line in re.findall(r'(?:P|new)\(([^)]+)\)', body)]
        assert values and all(len(row)==dims for row in values)
        return values

    def surface(angle, height, depth):
        # Interpolated envelope covering both head fits, in metre bind space.
        a = radians(angle)
        y = 1.395 + 1.31 * height
        sections = [(1.29,.095,.127), (1.35,.15,.17), (1.4,.21,.182),
                    (1.49,.209,.187), (1.55,.202,.182), (1.60,.185,.164),
                    (1.65,.15,.141)]
        for (y0,x0,z0),(y1,x1,z1) in zip(sections,sections[1:]):
            if y<=y1:
                t = (y-y0)/(y1-y0)
                return ((x0+(x1-x0)*t+depth)*sin(a),y,.022+(z0+(z1-z0)*t+depth)*cos(a))
        raise ValueError(height)

    def face(points, slot):
        u,v,w = points[:3]
        n = unit(cross(sub(v,u),sub(w,u)))
        i = len(vertices)
        for p in points:
            vertices.append(struct.pack('<8f4B4f',*p,*n,(slot+.5)/16,.0625,head,0,0,0,1,0,0,0))
        for j in range(2,len(points)):
            indices.extend((i,i+j-1,i+j))

    def bridge(a,b,slot):
        for i in range(len(a)):
            face([a[i-1],a[i],b[i],b[i-1]],slot)

    sections = contour('BandSections',3)
    for side in (-1,1):
        previous = None
        for a,low,high in sections:
            ring = [surface(side*a,low+(high-low)*t,d) for t,d in
                    [(0,-.008),(0,.007),(.2,.011),(.8,.011),(1,.007),(1,-.008)]]
            if previous:
                bridge(*( (previous,ring) if side<0 else (ring,previous)),9)
            previous=ring
        for name,slot,d in [('Ear',5,.012), ('Brow',5,.012), ('CheekBlade',9,.009),
                            ('Underside',7,.024),('BrowBar',1,.033),('EarBar',1,.033)]:
            pts = [(side*x,y) for x,y in contour(name,2)]
            if sum(pts[i-1][0]*y-pts[i-1][1]*x for i,(x,y) in enumerate(pts)) < 0:
                pts.reverse()
            ax,ay = (sum(col)/len(pts) for col in zip(*pts))
            def rim(span,depth):
                return [surface(ax+(x-ax)*span,ay+(y-ay)*span,depth) for x,y in pts]
            outer = rim(1,d)
            previous = rim(1,d-.013)
            bridge(previous,outer,9)
            previous=outer
            for span,relief in ((.87,.007),(.67,.012),(.37,.013)):
                ring = rim(span,d+relief*(.25 if slot==1 else 1))
                bridge(previous,ring,slot)
                previous=ring
            center=surface(ax,ay,d+(.0035 if slot==1 else .014))
            for i,p in enumerate(previous):
                face([previous[i-1],p,center],slot)
    (characters/'ion_guard.part').write_bytes(struct.pack('<II',len(vertices),len(indices))+
        b''.join(vertices)+struct.pack('<%dI'%len(indices),*indices))


if __name__ == '__main__':
    guard(Path(sys.argv[1]))
