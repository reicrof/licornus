from pathlib import Path
import sys
folder=Path(__file__).resolve().parent
sys.path.insert(0,str(folder.parents[1]/'tools'))
from parts import Library, Assembly, cylinder
from blender_parts import read_scene, y_up
base=Path(sys.argv[-1])/'Assets/ToonyTinyPeople/TT_WW1/model'
lib=Library()
import tempfile
import subprocess
from math import tau,cos,sin
tmp=tempfile.TemporaryDirectory()
tex=Path(tmp.name)/'kit.png'
subprocess.run(['ffmpeg','-y','-v','error','-i',base/'materials/TT_WW1_texture.tga',tex],check=True)
for weapon in ['rifle','mp18','shotgun','lewis','rifle_bayonet','grenade_A']:
    path=base/('extra_models' if weapon=='grenade_A' else 'weapons')/('w_'+weapon+'.FBX')
    for obj in read_scene(path):
        mesh=obj.data
        points=[y_up(obj.matrix_world@v.co) for v in mesh.vertices]
        # The stock is at +Z. Align the bore to the direction of travel.
        mesh.calc_loop_triangles()
        pts=[]; normals=[]; triangles=[]; uv=[]
        for tri in mesh.loop_triangles:
            n=len(pts)
            nx,ny,nz=y_up(obj.matrix_world.to_3x3() @ tri.normal)
            for j in tri.loops:
                x,y,z=points[mesh.loops[j].vertex_index]
                pts.append((-x,y,-z));normals.append((-nx,ny,-nz))
                u,v=mesh.uv_layers.active.data[j].uv
                uv.append((u,1-v))
            triangles.append((n,n+1,n+2))
        lib.add(weapon.lower(),pts,normals,triangles,uv=uv,png=tex)

def flag():
    pts=[];normals=[];uv=[];faces=[]
    curves={k:[] for k in ['sine','cosine','second','lag']}
    for side in [-1,1]:
        for j in range(11):
            for i in range(17):
                u,v=i/16,j/10
                x,y=3.2*u,2.4*v
                n=len(pts)
                phase=tau*1.3*x+.35*y
                shift=phase*.45+1.3
                deflected=[.32*u*sin(phase),.32*u*cos(phase),.12*u*sin(shift),.12*u*cos(shift)]
                pts.append((x*.982,y-u*u*.11,-sum(deflected)))
                normals.append((0,0,side));uv.append((u,1-v))
                for k,z in zip(curves,deflected):
                    curves[k].append((0,0,2*z))
                if i and j:
                    for f in [(n-18,n-17,n),(n-18,n,n-1)]:
                        faces.append(f if side>0 else f[::-1])
    project = Path(sys.argv[-1])
    texture = Path(tmp.name)/'flag.png'
    subprocess.run(['ffmpeg','-v','error','-y','-i',project/'Assets/MiniGames/FrontlineArcade/Resources/FrontlineArcadeFlag.jpg',
                '-vf','scale=512:384','-frames:v','1',texture],check=True)
    lib.add('cloth',pts,normals,faces,uv=uv,png=texture)
    lib.shape_keys('cloth',curves)
flag()
pole=Assembly()
pole.drum((0,3.5,0),.055,7,0x604731)
pole.ball((0,7,0),(.18,.18,.18),0xf2b85b)
pole.save(lib,'pole')
cap=Assembly()
cap.drum((0,.35,0),.372,.039,0xffffff)
cap.ball((0,.36,0),(.615,.42,.615),0xffffff)
cap.drum((0,.43,0),.286,.042,0xffffff)
cap.save(lib,'steel',rough=.52)
box=Assembly()
box.box((0,.45,0),(1.05,.88,.9),0xb86a13)
for x in (-.42,.42):
    box.box((x,.45,0),(.15,.98,1),0xffdb58)
for z in (-.46,.46):
    box.box((0,.45,z),(.46,.12,.04),0xffe26c)
    box.box((0,.45,z),(.12,.46,.04),0xffe26c)
box.save(lib,'crate')
canopy=Assembly()
canopy.ball((0,0,0),(2.7,.94,2.7),0xffbc20)
canopy.drum((0,-.14,0),1.25,.14,0xffe899)
canopy.save(lib,'chute')
lib.add('earth',[(-.5,0,-.5),(-.5,0,.5),(.5,0,.5),(.5,0,-.5)],[(0,1,0)]*4,[(0,1,2),(2,3,0)])
cylinder(lib,'disc',sides=64)
ball=Assembly();ball.ball((0,0,0),(1,1,1),0xffffff,sides=10);ball.save(lib,'shot')
def band(name,r):
    points=[];tri=[]
    for j in range(80):
        a=j*tau/80
        for dist in [1,r]: points.append((dist*sin(a),0,dist*cos(a)))
        k=j*2;l=(k+2)%160
        tri.extend([(k,l,k+1),(k+1,l,l+1)])
    lib.add(name,points,[(0,1,0)]*len(points),tri)
band('ring',.915)
band('line',.989)
lib.save(folder/'assets/kit.glb')
