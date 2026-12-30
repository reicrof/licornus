"""Rebuild DoubleDBounce's vector graphics and four spring blend shapes."""
from pathlib import Path
from math import sin, cos, tau
import subprocess
import tempfile
import sys
folder=Path(__file__).resolve().parent
sys.path.insert(0,str(folder.parents[1]/'tools'))
from parts import Library
from gamejam import import_media

project=Path(sys.argv[1])
import_media(folder,project)
lib=Library()
ink,pink=0x301e2b,0xf73266

def polygon(name,outline,color,origin=(0,0,0)):
    n=len(outline)
    lib.add(name,[origin,*outline],[(0,0,1)]*(n+1),
            [(0,k+1,(k+1)%n+1) for k in range(n)],color,rough=1)

def oval(name,x,y,w,h,z,color):
    polygon(name,[(x+w*cos(k*tau/24)/2,y+h*sin(k*tau/24)/2,z)
                  for k in range(24)],color,(x,y,z))

with tempfile.TemporaryDirectory() as tmp:
    frame = Path(tmp)/'art.png'
    source = project/'Assets/MiniGames/DoubleDBounce/Resources/DoubleDBounce/Art/girl_background1.jpg'
    subprocess.run(['ffmpeg','-v','error','-i',source,frame],check=True)
    lib.add('backdrop',[(-16,-9,0),(16,-9,0),(16,9,0),(-16,9,0)],[(0,0,1)]*4,
            [(0,1,2),(0,2,3)],0x777777,rough=1,uv=[(0,1),(1,1),(1,0),(0,0)],png=frame)

v=[(0,0,0)]
for k in range(17):
    t=min(k,16-k)/8
    u=1-t
    side=u**3+3*u*u*t*.92+3*u*t*t*.85
    drop=3*u*u*t*.3+3*u*t*t+t**3
    v.append((side*(.5 if k<=8 else -.5),-drop,0))
lib.add('spring',v,[(0,0,1)]*18,[(0,i+2,i+1) for i in range(16)],rough=1)
lib.shape_keys('spring', {
    'left': [(y,0,0) for x,y,z in v],
    'right': [(-y,0,0) for x,y,z in v],
    'in': [(3*x*y*(1+y),0,0) for x,y,z in v],
    'out': [(-3*x*y*(1+y),0,0) for x,y,z in v],
})
oval('dot',0,0,1,1,0,0xffffff)
for z,r,c in ((0,.38,ink),(.015,.32,pink)):
    heart=[]
    for k in range(32):
        a=-k*tau/32
        heart.append((r*sin(a)**3,r*(13*cos(a)-5*cos(2*a)-2*cos(3*a)-cos(4*a))/16+z,z))
    polygon('heart',heart,c,(0,z,z))
oval('heart',-.12,.13,.09,.14,.03,0xffcdcd)

# These are the source's 2D score markers, made entirely from flat shapes.
oval('mask',0,-.37,.68,.2,.01,ink)
oval('mask',0,-.06,.6,.72,.02,ink)
oval('body',0,-.05,.49,.61,.03,0xffffff)
oval('mask',0,.32,.57,.53,.04,0xffd6ad)
for side in (-1,1):
    oval('mask',.17*side,.27,.13,.075,.05,0xef404e)
    oval('mask',.1*side,.36,.065,.09,.06,ink)
oval('mask',0,.18,.12,.035,.06,ink)
v,tri=[],[]
for k in range(40):
    a=k*tau/40
    v.extend([(cos(a)*r,sin(a)*r,0) for r in (.86,.815)])
    i,j=k*2,(k+1)%40*2
    tri.extend([(i,j,i+1),(i+1,j,j+1)])
lib.add('bubble',v,[(0,0,1)]*80,tri,0xa6e5ff)
oval('bubble',-.4,.43,.14,.3,.01,0xffffff)
lib.save(folder/'assets/course.glb')
