"""Read the actual arena mesh exports and build the collision table from scene transforms."""
from pathlib import Path
import math
import re
import struct
import sys

folder = Path(__file__).resolve().parent
root = folder.parents[1]
sys.path.insert(0,str(root/'tools'))
from parts import Library, unity_mesh, cuboid
from gamejam import import_media
import animations

project = Path(sys.argv[1])
src = project/'Assets/MiniGames/Ultimatron'
art = src/'Art/Parkour'
lib = Library()


def stage():
    for name, mesh in [('floor','Octagonal floor'), ('core','Graphite center'),
                       ('seams','Floor and wall seams')]+[
            ('edge'+str(i),group+' landable edges') for i,group in enumerate(groups)]:
        points, faces = unity_mesh(art/(mesh+'.asset'))
        v = [(x,y,-z) for x,y,z,*_ in points]
        normals = [(x,y,-z) for *_,x,y,z in points]
        lib.add(name,v,normals,[(a,c,b) for a,b,c in faces],rough=.65)
    scene = (src/'Scenes/Ultimatron.unity').read_text()
    steps = {}
    def vec(key, text):
        line = re.search(key+r': \{(.+?)\}',text)[1]
        return [float(k.split(':')[1]) for k in line.split(',')]
    for item in scene.split('--- !u!1 &')[1:]:
        name = re.search(r'm_Name: (.*)',item)[1]
        if ' step ' not in name and name != 'Perimeter 0':
            continue
        x,y,z = vec('m_LocalPosition', item)
        size = vec('m_LocalScale', item)
        if name=='Perimeter 0':
            cuboid(lib,'perimeter',*size)
            continue
        group, number = name.split(' step ')
        index = int(number)-1
        if group == groups[0]:
            cuboid(lib,'step'+number,*size)
        if vec('m_LocalRotation',item) != [0,0,0,1]:
            raise ValueError(name)
        steps[groups.index(group)*6+index]=(x,-z,size[0]/2,size[2]/2,size[1])
    with (folder/'layout.h').open('w') as out:
        print('// Generated from Ultimatron.unity by export.py\nstatic const Block blocks[] = {',file=out)
        for i in range(24):
            x,z,w,d,h = steps[i]
            print('    {{%.6ff, %.6ff}, %.6ff, %.6ff, %.6ff},'%(x,z,w,d,h),file=out)
        print('};',file=out)


def wire(name, segments, thickness):
    v,n,t=[],[],[]
    for a,b in segments:
        tangent=[y-x for x,y in zip(a,b)]
        length=math.hypot(*tangent)
        if length<1.e-6:
            continue
        dx,dy,dz=[x/length for x in tangent]
        side=(-dy,dx,0) if abs(dz)<.99 else (0,-dz,dy)
        x,y,z=[f/math.hypot(*side) for f in side]
        up=(dy*z-dz*y,dz*x-dx*z,dx*y-dy*x)
        j=len(v)
        for normal in [(x,y,z),up,(-x,-y,-z),tuple(-k for k in up)]:
            for p in a,b:
                v.append(tuple(e+thickness*f for e,f in zip(p,normal)))
                n.append(normal)
        for k in range(0,8,2):
            q=(k+2)%8
            t.extend([(j+k,j+q,j+k+1),(j+k+1,j+q,j+q+1)])
    lib.add(name,v,n,t,rough=.28)


def shields():
    def circle(r, x, y, sides, phase=0):
        return [(x+r*math.cos(phase+i*math.tau/sides),
                 y+r*math.sin(phase+i*math.tau/sides),0) for i in range(sides)]
    def loop(s):
        return list(zip(s,s[1:]+s[:1]))
    hexes=loop(circle(1,0,0,60))
    r=.139
    for i in range(-5,6):
        for j in range(-5,6):
            x,y=1.5*i*r,(j+i%2*.5)*math.sqrt(3)*r
            for a,b in loop(circle(r,x,y,6)):
                if math.hypot(*a)<=1.01 and math.hypot(*b)<=1.01:
                    hexes.append((a,b))
    wire('lattice',hexes,.007)
    wire("rim",loop(circle(1,0,0,96)),.023)
    sphere=[]
    for k in range(6):
        t=k*math.pi/6
        sphere.extend(loop([(x*math.cos(t),y,x*math.sin(t)) for x,y,_ in circle(1,0,0,32)]))
    for j in range(-3,4):
        y=j*.25
        sphere.extend(loop([(x,y,z) for x,z,_ in circle(math.sqrt(1-y*y),0,0,32)]))
    wire('shell',sphere,.008)


def vault():
    # Tangent to the octagon at the bottom, circular at the crown.
    v,n,t,ribs=[],[],[],[]
    for row in range(33):
        q=math.pi*.5*row/32
        for col in range(128):
            a=math.tau*col/128
            r=18/math.cos((a+math.pi/8)%(math.pi/4)-math.pi/8)
            r=(18+(r-18)*math.cos(q)**4)*math.cos(q)
            v.append((r*math.sin(a),5+11*math.sin(q),r*math.cos(a)))
            n.append((-math.cos(q)*math.sin(a),-18/11*math.sin(q),-math.cos(q)*math.cos(a)))
            if not row: continue
            i=row*128+col
            j=row*128+(col+1)%128
            t.append((i-128,j-128,i))
            if row<32: t.append((j-128,j,i))
            if not col%8: ribs.append((v[i-128],v[i]))
            if row in (4,9,15,22,29) and col==127:
                ribs.extend((v[i-127+k],v[i-127+(k+1)%128]) for k in range(128))
    lib.add('dome',v,n,t,rough=.55)
    wire('ribs',ribs,.024)


def pulse():
    data=(src/'Resources/UltimatronArenaBass.bytes').read_bytes()
    tag,rate,duration,n=struct.unpack_from('<Iifi',data)
    assert tag==0x31414255 and duration>90
    values=struct.unpack_from(f'<{n}H',data,16)
    with (folder/'pulse.h').open('w') as out:
        print('// Generated from the supplied arena brightness envelope.\nenum { PULSE_RATE = %d };'%rate,file=out)
        print('static const unsigned char pulse[] = {',file=out)
        for i in range(0,90*rate+1,25):
            print('    '+', '.join(str(v>>8) for v in values[i:i+25])+',',file=out)
        print('};',file=out)


groups=['Cyan','Yellow','Magenta','Electric green']
stage()
vault()
shields()
lib.save(folder/'assets/parkour.glb')
if '--geometry' not in sys.argv:
    pulse()
    import_media(folder,project)
    animations.export(root,game=folder.name)
