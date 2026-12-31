"""Bake the primitive dimensions from NerfWarPresentation. Forward is -Z."""
from pathlib import Path
import sys

folder = Path(__file__).resolve().parent
sys.path.insert(0,str(folder.parents[1]/'tools'))
from parts import Library, Assembly
from gamejam import import_media
import animations

lib = Library()
navy, orange, yellow = 0x152339, 0xff561d, 0xffdc29
white = 0xffffff
arena = Assembly()
arena.box((0,-.15,0),(32,.3,32),0x727f70)
for side in (-1,1):
    arena.box((side*16.25,1.5,0),(.5,3,33),navy)
    arena.box((0,1.5,side*16.25),(32,3,.5),navy)
    arena.box((side*16.25,3,0),(.6,.15,33),orange)
    arena.box((0,3,side*16.25),(32,.15,.6),orange)
    arena.box((side*14.8,.012,0),(.10,.02,29.6),white)
    arena.box((0,.012,side*14.8),(29.6,.02,.10),white)
    for post in range(-14,15,4):
        arena.box((side*16,1.5,post),(.044,2.84,.13),0x2d445f)
        arena.box((post,1.5,side*16),(.13,2.84,.044),0x2d445f)
        arena.box((side*15.96,2.63,post),(.036,.12,1.66),0xffdf8a)
        arena.box((post,2.63,side*15.96),(1.66,.12,.036),0xffdf8a)
    for z in (-6,6):
        x = side*6
        arena.box((x,1.2,z),(3,2.4,4),0x197eac if x<0 else 0xff6330)
        arena.box((x,2.37,z),(3.04,.08,4.04),navy)
        for dz in (-2.01,2.01):
            arena.box((x,1.2,z+dz),(2.8,.16,.025),0xffff82)
        # Recessed banding on the two long faces. Keep trim inside the lid overhang.
        for face in (-1,1):
            panel = x + face * 1.507
            arena.box((panel,2.19,z),(.014,.048,3.96),white)
            for end in (-1,1):
                arena.box((panel,1.22,z+1.85*end),(.014,1.84,.082),navy)
                for row in range(3):
                    arena.box((panel,1.81-.11*row,z+1.57*end),(.014,.054,.32),0xffdf8a)
        arena.box((x,.14,z),(3.04,.23,4.04),navy)
arena.box((0,.014,0),(.10,.02,29.6),white)
arena.drum((0,.025,0),1.5,.03,navy,sides=64)
arena.drum((0,.045,0),1.25,.02,orange,sides=64)
arena.save(lib,'court')
sky = Assembly()
sky.ball((0,0,0),(208,208,208),0xa1d9f9,32,invert=True)
sky.save(lib,'sky',metal=1,rough=1)
start=Assembly()
start.drum((0,.022,0),.65,.02,white)
start.save(lib,'start')
beacon=Assembly()
beacon.drum((0,0,0),.65,.05,yellow)
beacon.drum((0,1.5,0),.0275,3,yellow)
beacon.save(lib,'beacon')
dart=Assembly()
dart.drum((0,0,0),.055,.32,0x0a99ff,True,sides=12)
dart.ball((0,0,-.16),(.13,)*3,orange,10)
dart.save(lib,'dart_flying')
dart.drum((0,-.065,0),.25,.018,yellow,sides=16)
dart.save(lib,'dart')
gun=Assembly()
gun.box((0,0,0),(.26,.27,.64),orange)
gun.box((0,-.2,.12),(.16,.30,.18),navy)
gun.box((0,.16,0),(.14,.08,.43),navy)
gun.drum((0,.025,-.36),.115,.28,0xffd11e,True)
gun.box((.135,.01,.05),(.015,.12,.32),white)
# Rear sight, paired safety stripes and a foam indicator on the slide.
gun.box((0,.21,.16),(.17,.025,.065),navy)
for side in (-1,1):
    gun.box((side*.064,.238,.16),(.034,.035,.055),yellow)
    gun.box((side*.138,.038,-.2),(.016,.10,.07),navy)
    gun.box((side*.138,.038,-.11),(.016,.10,.036),yellow)
gun.box((0,.182,-.25),(.032,.106,.044),yellow)
gun.box((0,-.025,.322),(.18,.108,.012),navy)
gun.save(lib,'blaster')
gun.box((0,-.025,.334),(.104,.04,.013),0x1accef)
gun.drum((0,.10,-.4),.0325,.26,0x1accef,True)
gun.save(lib,'loaded')
double=Assembly()
double.box((0,0,.12),(.4,.27,.55),orange)
double.box((0,-.2,.24),(.18,.3,.18),navy)
for side in (-1,1):
    double.drum((side*.14,.04,-.35),.12,.76,0x14a6d9,True)
double.save(lib,'double')
for side in (-1,1):
    double.ball((side*.14,.04,-.74),(.22,)*3,0xffe640)
double.save(lib,'flash')
shell=Assembly()
shell.ball((0,0,0),(.55,.65,.55),0x61d933,24)
shell.drum((0,0,0),.28,.16,navy)
shell.save(lib,'shell')
shell.ball((0,.36,0),(.15,)*3,orange)
shell.save(lib,'grenade')
for part,color in [('fuse',orange),('burst',0xffd94d)]:
    effect=Assembly()
    effect.ball((0,0,0),(1,)*3,color)
    effect.save(lib,part)
lib.save(folder/'assets/court.glb')
if '--geometry' not in sys.argv:
    animations.export(folder.parents[1], game=folder.name)
    import_media(folder,Path(sys.argv[1]))
