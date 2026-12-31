"""Bake the garden sky shader in view directions into an inward-facing strip."""
from functools import lru_cache
from math import cos, sin, tau, floor, exp, hypot
from pathlib import Path
import subprocess
import tempfile


@lru_cache(None)
def noise_sample(x,z):
    f=sin(127.1*x+311.7*z)*43758.5453
    return f-floor(f)


def curve(f):
    f=min(1,max(0,f))
    return f*f*(3-2*f)


def mix(a,b,t):
    return a+(b-a)*t


def noise(x,z):
    i,j=floor(x),floor(z)
    fx,fz=curve(x-i),curve(z-j)
    return mix(mix(noise_sample(i,j),noise_sample(i+1,j),fx),
               mix(noise_sample(i,j+1),noise_sample(i+1,j+1),fx),fz)


def sky(kit,source):
    # Read the supplied transparent sun without a Unity texture importer.
    ff=['ffmpeg','-nostdin','-loglevel','error','-y']
    face=subprocess.check_output(ff+['-i',source,'-vf','scale=256:256','-pix_fmt','rgba','-f','rawvideo','-'])
    w,h=2048,256
    norm=hypot(.25,.259,.933)
    sx,sy,sz=.25/norm,.259/norm,.933/norm
    rx,rz=sz/hypot(sx,sz),-sx/hypot(sx,sz)
    pixels=bytearray()
    for j in range(h):
        elev=.51-.78*(j+.5)/h
        y=sin(elev)
        t=max(0,y)**.55
        base=[mix(a,b,t) for a,b in zip((.58,.87,1.14),(.08,.42,1.15))]
        for i in range(w):
            az=tau*((i+.5)/w-.5)
            x,z=sin(az)*cos(elev),cos(az)*cos(elev)
            px,pz=(a*2.5/max(.08,y+.22) for a in (x,z))
            n=.57*noise(px,pz)+.28*noise(px*2.1+7,pz*2.1+7)+.15*noise(px*4.3+17,pz*4.3+17)
            cloud=.78*curve((n-.5368)/.1632)*curve(y/.12)
            dot=sx*x+sy*y+sz*z
            glow=exp((dot-1)/.0198375)
            color=[mix(mix(a,b,cloud)+glow*c,d,curve(-y/.24)) for a,b,c,d in
                   zip(base,(.94,.97,1),(.16,.12,.045),(.3,.42,.3))]
            if dot>.98:
                u=.5+(rx*x+rz*z)/(.23*dot)
                v=.5-((sz*rx-sx*rz)*y+sy*(rz*x-rx*z))/(.23*dot)
                if 0<=u<1 and 0<=v<1:
                    ix=4*(int(v*256)*256+int(u*256))
                    color=[mix(a,(face[ix+k]/255)**2.2,face[ix+3]/255) for k,a in enumerate(color)]
            pixels.extend(round(255*min(1,v)**(1/2.2)) for v in color)
    points,uv,tris,normals=[],[],[],[]
    nx,ny=96,14
    math_slope=(1-.35**2)**.5
    for j in range(ny+1):
        v=j/ny
        elev=.51-.78*v
        for i in range(nx+1):
            u=i/nx
            a=(u-.5)*tau
            points.append((sin(a)*cos(elev),sin(elev),-cos(a)*cos(elev)))
            # Face the camera on both sides of the horizon, away from the key light.
            normals.append((-.35*sin(a),-math_slope,.35*cos(a)))
            uv.append((u,.002+.996*v))
            if i and j:
                k=len(points)-1
                tris.extend([(k-nx-2,k-1,k),(k-nx-2,k,k-nx-1)])
    with tempfile.TemporaryDirectory() as tmp:
        png=Path(tmp)/'clouds.png'
        subprocess.run(ff+['-f','rawvideo','-s',f'{w}x{h}','-pix_fmt','rgb24','-i','-','-frames:v','1',png],
                       input=pixels,check=True)
        kit.add('sky',points,normals,tris,uv=uv,png=png,rough=1)
