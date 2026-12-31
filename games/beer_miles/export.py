"""Import course, spectators and the runner's props from the supplied project."""
from pathlib import Path
import sys
import json
import math
import subprocess
from PIL import Image

folder = Path(__file__).resolve().parent
sys.path.insert(0,str(folder.parents[1]/'tools'))
from parts import Library
from gamejam import import_media
from animations import export

project = Path(sys.argv[1]).resolve()
games = project/'Assets/MiniGames'
import_media(folder,project)
export(folder.parents[1],game=folder.name)
subprocess.run(['blender','-b','--factory-startup','-t','2','-noaudio','--python-exit-code','1',
                '-P',folder/'street.py','--',project],check=True)

# Opaque cutouts from the original sheet. Trace horizontal spans of the alpha
# mask in four-pixel rows so the fans need no transparent material or shader.
sheet = games/'eXtreme/Modes/eXtremePancakeDerby/Stadium/Classic fans cheering.png'
atlas = Image.open(sheet)
seats = json.loads((games/'BeerMiles/Resources/BackBay/BeerMiles-CrowdLayout.json').read_text())
# Two staggered ranks facing the starting gantry, behind the chase camera.
for i in range(52):
    template = seats['spectators'][(i*17) % len(seats['spectators'])]
    seats['spectators'].append(dict(template, x=(i%26-12.5)*.86+.35*(i//26),
        y=.02+.29*(i//26), z=-6.38-.74*(i//26), facingX=0))
lib = Library()
for group in range(4):
    verts,norms,uv,faces=[],[],[],[]
    for fan in seats['spectators'][group::4]:
        style=fan['style']
        u0=128*(style%12)
        v0=128*(15-style//12*8-int(fan['phase']*8)%8)
        scale=1.37/fan['standingOpaquePx']
        x,y,z=fan['x'],fan['y']-scale*fan['feetOpaqueFromBottomPx'],-fan['z']
        sign=fan['facingX']
        for row in range(0,128,4):
            first=None
            for col in range(129):
                inside=col<128 and atlas.getpixel((u0+col,v0+row+2))[3]>128
                if first is None and inside:
                    first=col
                if first is not None and not inside:
                    n=len(verts)
                    for a,b in [(first,row),(col,row),(col,row+4),(first,row+4)]:
                        along = (a-64)*scale
                        verts.append((x if sign else x+along,y+(128-b)*scale,z+sign*along))
                        norms.append((sign,0,0) if sign else (0,0,-1))
                        uv.append(((u0+a)/1536,(v0+b)/2048))
                    faces.extend([(n,n+1,n+2),(n,n+2,n+3),(n,n+2,n+1),(n,n+3,n+2)])
                    first=None
    lib.add('fans'+str(group),verts,norms,faces,uv=uv,png=sheet)
v=[(0,0,0)]
for i in range(32):
    a=math.tau*i/32
    r=1+.12*math.sin(5*a)+.04*math.cos(11*a)
    v.append((r*math.cos(a),0,r*math.sin(a)))
lib.add('puddle',v,[(0,1,0)]*len(v),[(0,1+(k+1)%32,1+k) for k in range(32)],rough=.19)
lib.save(folder/'assets/crowd.glb')
