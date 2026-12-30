"""Bake the GameJam LibHand mesh into the menu atlas using its orthographic camera."""
from math import sqrt, ceil, floor
from struct import unpack_from, iter_unpack
from PIL import Image


def unit(v):
    v = tuple(v)
    scale = max(1e-12, sqrt(sum(n*n for n in v)))
    return tuple(n/scale for n in v)


def hand(source):
    data = source.read_bytes()
    n, count = unpack_from("<II", data)
    assert len(data) == 8+12*n+4*count
    vertices = list(iter_unpack("<fff", data[8:8+12*n]))
    faces = list(iter_unpack("<III", data[8+12*n:]))
    normals = [[0.,0.,0.] for _ in vertices]
    for tri in faces:
        a,b,c = (vertices[k] for k in tri)
        x,y,z = (b[i]-a[i] for i in range(3))
        u,v,w = (c[i]-a[i] for i in range(3))
        for k in tri:
            normals[k][0] += y*w-z*v
            normals[k][1] += z*u-x*w
            normals[k][2] += x*v-y*u
    normals = list(map(unit, normals))
    projected = [(96*(1+x),120*(1.4-y),z) for x,y,z in vertices]
    depth = [float("inf")] * (192*288)
    result = Image.new("RGBA",(192,288))
    pixels = result.load()
    for i,j,k in faces:
        (a,b,z0),(c,d,z1),(e,f,z2) = projected[i],projected[j],projected[k]
        det = (d-f)*(a-e)+(e-c)*(b-f)
        if abs(det)<1e-8:
            continue
        for y in range(max(0,floor(min(b,d,f))),min(288,ceil(max(b,d,f)))):
            for x in range(max(0,floor(min(a,c,e))),min(192,ceil(max(a,c,e)))):
                s = ((d-f)*(x+.5-e)+(e-c)*(y+.5-f))/det
                t = ((f-b)*(x+.5-e)+(a-e)*(y+.5-f))/det
                u = 1-s-t
                z = s*z0+t*z1+u*z2
                if min(s,t,u)<0 or z>=depth[y*192+x]:
                    continue
                depth[y*192+x] = z
                nx,ny,nz = unit(s*p+t*q+u*r for p,q,r in zip(normals[i],normals[j],normals[k]))
                if nz>0:
                    nx,ny,nz = -nx,-ny,-nz
                light = min(1,max(0,-.35*nx+.42*ny-.82*nz))
                reflected = -2*ny*nz
                strip = max(0,1-abs(reflected-.26))**6
                edge = (1+nz)**2
                spec = 1.2*light**28 + .85*strip + .7*edge
                pixels[x,y] = tuple(int(min(255,v)) for v in
                    (80+170*light+140*spec,39+131*light+124*spec,6+28*light+114*spec,255))
    return result
