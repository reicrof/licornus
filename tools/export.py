"""Run in Blender on ClassicHands.blend. Export a single rig, unrigged wardrobe
streams indexed to that rig, and standalone local-space animation tracks."""
from pathlib import Path
import bpy,sys,math,json,struct,re,gzip,io
from mathutils import Vector,Quaternion
base=Path(bpy.data.filepath).parents[3]
sys.path.insert(0,str(Path(bpy.data.filepath).parent))
sys.dont_write_bytecode=True
import poses
assets=base/'Assets'
res=assets/'Resources'
ward=assets/'MiniGames/ToadLight/Shared/Wardrobe'
out=Path('assets/characters')
out.mkdir(exist_ok=True,parents=True)
rig=bpy.data.objects['ClassicRig'].data
names=[v.name for v in next(x for x in bpy.data.objects if 'Classic Enhanced' in x.name).vertex_groups]
bones=[rig.bones[n] for n in names]
def pos(v): return Vector((v.x,v.z,-v.y))
def axis(a,d): return Quaternion(Vector(a),math.radians(d))
def point(i):return pos(bones[i].head_local)
def parent(n):
    b=rig.bones[n].parent
    return b.name if b else '-'
def clip(name,length,frames,folder='assets/animations'):
    dst=Path(folder)
    dst.mkdir(parents=True,exist_ok=True)
    with (dst/(name+'.clip')).open('w') as f:
        print(length,len(frames),file=f)
        for n in names:
            if not any(n in frame for frame in frames): continue
            print(n,parent(n),end='',file=f)
            for frame in frames:
                q=frame.get(n,Quaternion())
                print(' '+' '.join(f'{a:.6g}' for a in (q.x,q.y,q.z,q.w)),end='',file=f)
            print(file=f)
def hands(k):
    ret={}
    for side in ('Left','Right'):
        for j,n in enumerate(names[names.index(side+'Hand')+1:names.index(side+'Hand')+16]):
            q=poses.rotation(k,j,side=='Left')
            ret[n]=Quaternion((q.w,q.x,q.z,-q.y))
    return ret
for k in poses.poses:
    clip(k.lower().replace(' ','_'),1,[hands(k)])
def frame(t,mode='idle',ride=False,push=False):
    walk=mode in ('walk','run')
    push=math.sin(t*math.pi) if push else 0
    wave=math.sin(t*math.tau)
    d=hands('Narrow grip' if ride else 'Point' if push>.1 else 'Relaxed')
    d['Spine']=axis((1,0,0),18 if ride else (7 if walk else 2)*wave)
    for side,s in [('Left',-1),('Right',1)]:
        p=push if s>0 else 0
        lean=wave*s*(40 if mode=='run' else 21) if walk else wave*3
        d[side+'UpperArm']=axis((1,0,0),(-60 if ride else -8)+lean-p*61) @ axis((0,0,1),(-75+p*5)*s)
        d[side+'LowerArm']=axis((0,1,0),(-22 if ride else -35 if walk else -10)*s)
        d[side+'UpperLeg']=axis((1,0,0),-70 if ride else -lean if walk else 0)
        d[side+'LowerLeg']=axis((1,0,0),76 if ride else max(0,lean*1.5) if walk else 0)
    return d
for k,d in [('idle',3),('walk',1.2),('run',.65)]:
    clip(k,d,[frame(i/8,k) for i in range(9)],'assets/animations')
import runpy
for exporter in Path('games').glob('*/export_clips.py'):
    def save(name, duration, frames):
        clip(name, duration, frames, exporter.parent / 'assets/animations')
    runpy.run_path(str(exporter))['export'](frame, save)
nodes=[];inv=bytearray()
for i,b in enumerate(bones):
    p=point(i)
    node=dict(name=b.name,translation=list(p-point(names.index(b.parent.name)) if b.parent else p))
    if b.children:node['children']=[names.index(c.name) for c in b.children]
    nodes.append(node)
    inv+=struct.pack('<16f',1,0,0,0,0,1,0,0,0,0,1,0,-p.x,-p.y,-p.z,1)
nodes.append(dict(mesh=0,skin=0))
# Interleaved glTF position, normal, palette UV, joints and normalized float weights.
vertex=struct.Struct('<8f4B4f')
def vert(p,n,k,b=(0,0,0,0),w=(1,0,0,0),uv=None):
    return vertex.pack(*p,*n,*(uv or ((k+.5)/16,.0625)),*b,*w)
def part(name,v,ix):
    data=struct.pack('<II',len(v),len(ix))+b''.join(v)+struct.pack('<%dI'%len(ix),*ix)
    (out/(name+'.part')).write_bytes(data)
    return data
def mesh(path):
    s=path.read_text()
    def val(key):return re.search(r'\b'+key+r': (\S+)',s).group(1)
    size=int(val('m_VertexCount'))
    data=bytes.fromhex(re.match('[a-fA-F0-9]+',val('_typelessdata'))[0])
    idx=[i[0] for i in struct.iter_unpack('<I' if int(val('m_IndexFormat')) else '<H',bytes.fromhex(re.match('[a-fA-F0-9]+',val('m_IndexBuffer'))[0]))]
    return s,size,data,idx
def body(name,k):
    s,N,data,ix=mesh(ward/(name+'.asset'))
    delta={}
    if '    - firstVertex:' in s:
        count=int(re.search(r'- firstVertex: 0\s+vertexCount: (\d+)',s).group(1))
        for i,r in enumerate(re.finditer(r'- vertex: \{x: (.*?), y: (.*?), z: (.*?)\}\n.*?\n.*?\n +index: (\d+)',s)):
            if i>=count: break
            delta[int(r[4])]=Vector(tuple(map(float,r.groups()[:3])))
    colors=[0,1,2,3,4,5,6,7,8,9,10,11,12,13,14]
    if k in (1,6):colors=[0,2,8,4,4,5,9,7,7,7,9,5,3,0,7,8]
    if k==2:colors=[0,2,8,4,6,4,9,7,7,6,6,7,2,0,7]
    for fit in range(2 if k!=6 else 1):
        vs=[]
        for i in range(N):
            row=struct.unpack_from('<6f',data,24*i)
            w=struct.unpack_from('<4f4i',data,len(data)-32*N+32*i)
            p=Vector(row[:3])+(delta.get(i,Vector((0,0,0))) if fit else Vector((0,0,0)))
            c=int(struct.unpack_from('<f',data,(24*N+15)//16*16+i*(len(data)//N-56)+8)[0]+.5)
            vs.append(vert(pos(p)*100,pos(Vector(row[3:])),colors[c%len(colors)],[j if j<len(names) else names.index('LeftUpperLeg' if j==51 else 'RightUpperLeg' if j==52 else 'Spine') for j in w[4:]],w[:4]))
        part('body%d_%d'%(k,fit),vs,ix)
for k,n in [(0,'Casual'),(1,'GoldenKnight'),(2,'Clue'),(6,'GoldenHelm')]:body(n,k)
def head(n,f,k):
    s,N,data,ix=mesh(f)
    vs=[]
    # Project in GameJam head-local space. Split the rim so interpolation
    # across a triangle never crosses between face ink and a palette swatch.
    if k==0:
        rows=[struct.unpack_from('<6f',data,i*24) for i in range(N)]
        seam={}
        for i in range(0,len(ix),3):
            front=sum(rows[j][2] for j in ix[i:i+3])>0
            for j in range(i,i+3):
                key=(ix[j],front)
                if key not in seam:
                    seam[key]=len(vs)
                    x,y,z,a,b,c=rows[ix[j]]
                    uv=((224+320*x/.86)/448,(288-320*y/.86)/512) if front else None
                    vs.append(vert((-.3896*x,1.499+.408*y,.018+.372*z),(-a,b,c),k,(names.index('Head'),0,0,0),uv=uv))
                ix[j]=seam[key]
    else:
        for i in range(N):
            x,y,z,a,b,c=struct.unpack_from('<6f',data,i*24)
            vs.append(vert((-.3896*x,1.499+.408*y,.018+.372*z),(-a,b,c),k,(names.index('Head'),0,0,0)))
    for i in range(0,len(ix),3):ix[i],ix[i+2]=ix[i+2],ix[i]
    part(n,vs,ix)
for j,g in enumerate(['Male','Female']):
    head('head%d'%j,res/('EnhancedHead'+g+'.asset'),0)
    for f in (res/'FacialHair').glob(g+'*.asset'):
        head('face%d_'%j+f.stem[len(g):],f,15)
for i in range(1,33):
    f=res/('EnhancedHair%d.asset'%i)
    if i==1:f=res/'EnhancedAfro.asset'
    if not f.exists(): f=res/'ClassicHairMeshes'/('Hair%d.asset'%i)
    head('hair%d'%i,f,15)
def western(filename,k):
    f=io.BytesIO(gzip.decompress((res/filename).read_bytes()))
    def integer():return struct.unpack('<i',f.read(4))[0]
    def string():return f.read(f.read(1)[0]).decode()
    mapping=[names.index(string()) for _ in range(integer())]
    if k==3:
        for _ in range(12):
            f.seek(24,1)
            f.seek(integer()*integer()*2,1)
        f.seek(512*512,1)
    rec=struct.Struct('<3f3h2f9B4B4H')
    for fit in range(2):
        rows=list(rec.iter_unpack(f.read(integer()*rec.size)))
        ix=[];skin=0
        for g in range(2):
            for a,b,c in struct.iter_unpack('<3I',f.read(integer()*4)):
                ix.extend([a,c,b])
            if g==0:skin=max(ix,default=-1)+1
        vs=[]
        for i,p in enumerate(rows):
            c=0 if p[11] else [4,5,2,7,8,3,10,6,9][p[8]%9]
            vs.append(vert((-p[0],p[2],p[1]),(-p[3]/32767,p[5]/32767,p[4]/32767),c,
                [mapping[j] for j in p[-8:-4]],[x/65535 for x in p[-4:]]))
        # The western hats are disjoint components weighted to the head.
        for hat in (False, True):
            selected = [i for j in range(0,len(ix),3)
                        if (min(rows[v][2] for v in ix[j:j+3]) > 1.51) == hat
                        for i in ix[j:j+3]]
            remap = {idx:n for n,idx in enumerate(sorted(set(selected)))}
            part(('hat' if hat else 'body')+'%d_%d'%(k,fit),[vs[i] for i in remap],
                 [remap[i] for i in selected])
        if k==3:
            while string():
                f.seek(integer()*rec.size,1)
                for _ in range(2):f.seek(integer()*4,1)
western('Saloon09.bytes',3)
western('BanditPlayerFit.bytes',4)
def suit():
    data=(ward/'SpaceSuit.asset').read_bytes()
    def u(p):return struct.unpack_from('<I',data,p)[0]
    for fit,m in enumerate(re.finditer(b'[MF]Suit',data)):
        p=m.start()
        n,t=u(p+80),u(p+64)
        start=data.index(struct.pack('<I',t*4),p)+4
        ix=struct.unpack_from('<%dI'%t,data,start)
        v=data.index(struct.pack('<I',n),start+t*4)+68
        assert u(v-4)>=n*92
        vs=[]
        for i in range(n):
            row=struct.unpack_from('<6f',data,v+24*i)
            w=struct.unpack_from('<4f4i',data,v+((n*60+15)//16)*16+32*i)
            region=round(struct.unpack_from('<f',data,v+((n*24+15)//16)*16+i*36+8)[0])
            vs.append(vert(pos(Vector(row[:3]))*100,pos(Vector(row[3:])),[6,7,9,2,5,4,8,10][region%8],[j if j<len(names) else names.index('LeftUpperLeg' if j==51 else 'RightUpperLeg' if j==52 else 'Spine') for j in w[4:]],w[:4]))
        part('body5_%d'%fit,vs,ix)
suit()
# tools/faces.py renders the default fit using the same compositor as the host.
def glb():
    png=Path('.cache/neutral.png').read_bytes()
    data=inv+png
    data+=bytes(-len(data)%4)
    begin=len(data)
    vertices=bytearray();indices=[]
    for name in ['body0_0','head0','hair21']:
        partdata=(out/(name+'.part')).read_bytes()
        n,t=struct.unpack_from('<II',partdata)
        indices.extend(a+len(vertices)//52 for a in struct.unpack_from('<%dI'%t,partdata,8+52*n))
        vertices.extend(partdata[8:8+52*n])
    data+=vertices+struct.pack('<%dI'%len(indices),*indices)
    def acc(view,typ,num,code=5126,off=0):return dict(bufferView=view,byteOffset=off,componentType=code,count=num,type=typ)
    def view(offset,size):return dict(buffer=0,byteOffset=offset,byteLength=size)
    manifest=dict(asset=dict(version='2.0',generator='licornus'),scene=0,scenes=[dict(nodes=[0,len(bones)])],
        nodes=nodes,skins=[dict(joints=list(range(len(bones))),inverseBindMatrices=0)],
        meshes=[dict(primitives=[dict(attributes=dict(POSITION=1,NORMAL=2,TEXCOORD_0=3,JOINTS_0=4,WEIGHTS_0=5),indices=6,material=0)])],
        buffers=[dict(byteLength=len(data))],bufferViews=[view(0,len(inv)),view(len(inv),len(png)),dict(**view(begin,len(vertices)),byteStride=52),view(begin+len(vertices),len(indices)*4)],
        accessors=[acc(0,'MAT4',len(bones)),dict(**acc(2,'VEC3',len(vertices)//52),min=[-1,0,-1],max=[1,2,1]),acc(2,'VEC3',len(vertices)//52,off=12),acc(2,'VEC2',len(vertices)//52,off=24),acc(2,'VEC4',len(vertices)//52,5121,32),acc(2,'VEC4',len(vertices)//52,off=36),acc(3,'SCALAR',len(indices),5125)],
        images=[dict(bufferView=1,mimeType='image/png')],textures=[dict(source=0)],
        materials=[dict(name='Wardrobe',pbrMetallicRoughness=dict(baseColorTexture=dict(index=0),metallicFactor=0,roughnessFactor=.65))])
    s=json.dumps(manifest,separators=(',',':'))
    raw=s.encode()
    raw+=b' '*(-len(raw)%4)
    (out/'humanoid.glb').write_bytes(struct.pack('<4sIII4s',b'glTF',2,28+len(raw)+len(data),len(raw),b'JSON')+raw+struct.pack('<I4s',len(data),b'BIN\0')+data)
glb()
def cap():
    vs=[];ix=[]
    def add(x,y,z,n):
        vs.append(vert((x,y,z),n,1,(names.index("Head"),0,0,0)))
    for j in range(7):
        for i in range(32):
            theta=math.tau*i/32;latitude=math.pi*j/14
            n=(math.sin(theta)*math.cos(latitude),math.sin(latitude),math.cos(theta)*math.cos(latitude))
            add(n[0]*.231,1.585+.166*n[1],.02+.217*n[2],n)
            if j:
                a,b=32*(j-1)+i,32*(j-1)+(i+1)%32
                ix.extend([a,b,b+32,b+32,a+32,a])
    a=len(vs)
    for x,z in [(-.16,.1),(.16,.1),(.16,.33),(-.16,.33)]:add(x,1.59,z,(0,1,0))
    ix.extend([a,a+2,a+1,a,a+3,a+2])
    part("cap",vs,ix)
cap()

def helmet():
    vs, ix = [], []
    for row in range(16):
        for col in range(32):
            # A closed face shield with a painted rim and metallic shell.
            slot = 9 if row in (5,11) else 5
            if 4 < row < 12 and min(col,31-col) < 7:
                slot = 8 if row == 10 else 14
            for j,i in [(row,col),(row,col+1),(row+1,col+1),(row+1,col)]:
                a,b = math.tau*i/32, math.pi*(j/16-.5)*.99
                n=(math.sin(a)*math.cos(b),math.sin(b),math.cos(a)*math.cos(b))
                vs.append(vert((n[0]*.262,1.5+.274*n[1],.02+.254*n[2]),n,slot,(names.index('Head'),0,0,0)))
            a=len(vs)-4
            ix.extend([a,a+1,a+2,a+2,a+3,a])
    part('helmet',vs,ix)
helmet()
