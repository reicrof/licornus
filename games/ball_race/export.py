"""Rebuild the Unity sphere primitive and import Ball Race media."""
from math import cos, sin, pi
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[2]/'tools'))
from parts import Library
from gamejam import import_media

folder = Path(__file__).resolve().parent
import_media(folder, Path(sys.argv[1]))
lib = Library()
v, triangles = [], []
for j in range(13):
    el = pi*(j/12-.5)
    for i in range(24):
        a = 2*pi*i/24
        v.append((cos(el)*sin(a), sin(el), cos(el)*cos(a)))
        if j:
            p, q = j*24+i, j*24+(i+1)%24
            if j > 1:
                triangles.append((p-24, q-24, p))
            if j < 12:
                triangles.append((p, q-24, q))
lib.add('marble', v, v, triangles, metal=.16, rough=.18)
lib.add('board', [(-.5,0,-.5),(-.5,0,.5),(.5,0,.5),(.5,0,-.5)],
        [(0,1,0)]*4, [(0,1,2),(0,2,3)])
lib.save(folder/'assets/marble.glb')
