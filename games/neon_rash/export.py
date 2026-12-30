"""Convert the supplied lightcycle and the original ramp models. The dome
uses the mounted court's live collision profile, not the older review prefab.
"""
from pathlib import Path
from math import sin, cos, tau, hypot
import sys

folder = Path(__file__).resolve().parent
sys.path.insert(0, str(folder.parents[1]/'tools'))
from parts import Library, unity_mesh
from ion import equipment
from gamejam import import_media

project = Path(sys.argv[1])
src = project/'Assets/MiniGames/Ultimatron'
lib = Library()
equipment(src/'Resources', 'Bike', lib)
def bands(name, rings, sides):
    points, normals, faces = [], [], []
    for width, depth, y, thickness in rings:
        for i in range(sides):
            j=len(points)
            for a,dy in [(i,0),(i,thickness),(i+1,thickness),(i+1,0)]:
                t=tau*a/sides
                points.append((width*sin(t),y+dy,depth*cos(t)))
                normals.append((-sin(t),0,-cos(t)))
            faces.extend([(j,j+1,j+2),(j,j+2,j+3),(j+2,j+1,j),(j+3,j+2,j)])
    lib.add(name,points,normals,faces)

bands('rim', [(95.85,95.85,.03,.09),(95.85,95.85,1.52,.06)],96)
bands('guard', [(.56,1.58,.16,.047),(.56,1.58,.6,.043),(.53,1.55,.96,.04),
                (.43,1.25,1.29,.032),(.3,.85,1.48,.03)],28)



def ramp(name, source, mirror=False):
    vertices, faces = unity_mesh(src/'NeonRash'/(source+'.asset'))
    scale = -1.2 if mirror else 1.2
    lib.add(name, [(scale*x, y, z) for x,y,z,*_ in vertices],
            [(x/scale, y, z) for *_,x,y,z in vertices],
            [(a,c,b) for a,b,c in faces] if mirror else faces, rough=.36)


ramp('ramp', 'Closed launch wedge')
ramp('left', 'Cyan ramp perimeter half', True)
ramp('right', 'Cyan ramp perimeter half')


def shell(name, trim):
    p, n, faces = [], [], []

    def panel(a, b, c, d, normal):
        i = len(p)
        p.extend([a,b,c,d])
        n.extend([normal]*4)
        faces.extend([(i,i+1,i+2),(i,i+2,i+3)])

    def at(radius, height, theta):
        return radius*sin(theta), height, radius*cos(theta)

    rings = [(96,0), (96,13.326), (85.286,28.8), (47.974,44.274), (0,55.326)]
    for (r,y),(s,h) in zip(rings,rings[1:]):
        for i in range(128):
            a,b = tau*i/128, tau*(i+1)/128
            m = (a+b)*.5
            length = hypot(h-y,r-s)
            normal = at((y-h)/length,(s-r)/length,m)
            if trim:
                v,w = max(0,r-.045),max(0,s-.045)
                if i%2==0: panel(at(v,y-.032,a),at(w,h-.032,a),at(w,h-.032,a+.0016),at(v,y-.032,a+.0016),normal)
                panel(at(v,y-.032,a),at(v,y+.036,a),at(v,y+.036,b),at(v,y-.032,b),normal)
            else:
                panel(at(r,y,a),at(s,h,a),at(s,h,b),at(r,y,b),normal)
    lib.add(name,p,n,faces)


shell('vault',False)
shell('ribs',True)
lib.save(folder/'assets/ion.glb')
if "--geometry" not in sys.argv: import_media(folder,project)
