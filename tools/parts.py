"""Write named static GLB parts. Positions are Y-up, front is +Z."""
from pathlib import Path
import struct
import re
import json


def unity_mesh(path):
    """Read interleaved position/normal streams. Importers choose winding and axes."""
    text = path.read_text()
    def field(key):
        # Unity can suffix the index byte string with a YAML 'y' marker.
        suffix = 'y?' if key == 'm_IndexBuffer' else ''
        match = re.search(r'^\s*' + key + r':\s*([0-9a-fA-F]+)' + suffix + r'\s*$', text, re.M)
        if not match:
            raise ValueError(f'{path}: missing or invalid {key}')
        return match[1]

    count = int(field('m_VertexCount'))
    raw = bytes.fromhex(field('_typelessdata'))
    if count <= 0 or len(raw) not in tuple(n * count for n in (24, 32, 48, 56, 96)):
        raise ValueError(f'{path}: invalid vertex stride')
    stride = len(raw) // count
    vertices = [struct.unpack_from('<6f', raw, i * stride) for i in range(count)]
    index = int(field('m_IndexFormat'))
    data = bytes.fromhex(field('m_IndexBuffer'))
    if index not in (0, 1) or not data or len(data) % (12 if index else 6):
        raise ValueError(f'{path}: invalid triangle index stream')
    triangles = list(struct.iter_unpack('<3I' if index else '<3H', data))
    if any(max(tri) >= count for tri in triangles):
        raise ValueError(f'{path}: vertex index out of bounds')
    return vertices, triangles


class Library:
    def __init__(self):
        self.data = bytearray()
        self.doc = dict(asset=dict(version="2.0"), scene=0, scenes=[dict(nodes=[])],
                        nodes=[], meshes=[], accessors=[], bufferViews=[], buffers=[], materials=[])
        self.meshes = {}
        self.textures = {}

    def view(self, data):
        views = self.doc["bufferViews"]
        views.append(dict(buffer=0, byteOffset=len(self.data), byteLength=len(data)))
        self.data.extend(data)
        self.data.extend(bytes(-len(data) % 4))
        return len(views)-1

    def stream(self, values, size):
        indices = size == 1
        fmt = struct.Struct("<I" if indices else f"<{size}f")
        data = b"".join(fmt.pack(*v) for v in values)
        entry = dict(bufferView=self.view(data), componentType=5125 if indices else 5126,
                     count=len(values), type="SCALAR" if indices else f"VEC{size}")
        if size == 3:
            entry.update(min=list(map(min, zip(*values))), max=list(map(max, zip(*values))))
        self.doc["accessors"].append(entry)
        return len(self.doc["accessors"])-1

    def add(self, name, positions, normals, triangles, color=0xffffff, metal=0, rough=.8, uv=None, png=None):
        if name not in self.meshes:
            n = len(self.meshes)
            self.doc["scenes"][0]["nodes"].append(n)
            self.doc["nodes"].append(dict(name=name, mesh=n))
            mesh = dict(name=name, primitives=[])
            self.doc["meshes"].append(mesh)
            self.meshes[name] = mesh
        attrs = dict(POSITION=self.stream(positions,3), NORMAL=self.stream(normals,3))
        ix = self.stream([(i,) for tri in triangles for i in tri],1)
        pbr = dict(metallicFactor=metal, roughnessFactor=rough)
        if color != 0xffffff:
            pbr["baseColorFactor"] = [((color >> bit & 255)/255)**2.2 for bit in (16,8,0)]+[1]
        if png:
            attrs["TEXCOORD_0"] = self.stream(uv,2)
            images = self.doc.setdefault("images",[])
            path = Path(png)
            if path not in self.textures:
                index = self.textures[path] = len(images)
                images.append(dict(bufferView=self.view(path.read_bytes()), mimeType="image/png"))
                self.doc.setdefault("textures",[]).append(dict(source=index))
            pbr["baseColorTexture"] = dict(index=self.textures[path])
        materials = self.doc["materials"]
        self.meshes[name]["primitives"].append(dict(attributes=attrs, indices=ix, material=len(materials)))
        materials.append(dict(name=name, pbrMetallicRoughness=pbr))

    def shape_keys(self, name, deltas):
        """Attach up to four ordered position deltas to a single rigid primitive."""
        mesh = self.meshes[name]
        primitive, = mesh["primitives"]
        n = self.doc["accessors"][primitive["attributes"]["POSITION"]]["count"]
        if not 1 <= len(deltas) <= 4 or any(len(d) != n for d in deltas.values()):
            raise ValueError(f"Unexpected shape keys for {name}")
        mesh["extras"] = {"targetNames": list(deltas)}
        primitive["targets"] = [{"POSITION": self.stream(d,3)} for d in deltas.values()]

    def save(self, path):
        self.doc["buffers"] = [dict(byteLength=len(self.data))]
        raw = json.dumps(self.doc).encode()
        raw += b" "*(-len(raw)%4)
        path.write_bytes(struct.pack("<4sIII4s",b"glTF",2,28+len(raw)+len(self.data),len(raw),b"JSON")+
                         raw+struct.pack("<I4s",len(self.data),b"BIN\0")+self.data)


def cylinder(lib, name, sides=48, color=0xffffff, metal=0, rough=.8):
    """Unit radius, unit height and origin at the center. Y points up."""
    from math import cos, sin, tau
    v, normals, faces = [], [], []
    for i in range(sides):
        a = tau*i/sides
        x, z = sin(a), cos(a)
        v.extend([(x, -.5, z), (x, .5, z)]*2)
        normals.extend([(x,0,z), (x,0,z), (0,-1,0), (0,1,0)])
        j, k = i*4, ((i+1)%sides)*4
        faces.extend([(j,k,k+1),(j,k+1,j+1)])
        if 0 < i < sides-1:
            faces.extend([(2,k+2,j+2),(3,j+3,k+3)])
    lib.add(name,v,normals,faces,color,metal,rough)


def cuboid(lib, name, width=1, height=1, depth=1, color=0xffffff, rough=.88):
    """Centred flat-colour prop without the tiling of the host's construction boxes."""
    points, normals, faces = [], [], []
    for axis in range(3):
        for sign in (-1, 1):
            start = len(points)
            for x, y in ((-1,-1), (1,-1), (1,1), (-1,1)):
                vec = [0,0,0]
                vec[axis], vec[(axis+1)%3], vec[(axis+2)%3] = sign, x, y*sign
                points.append(tuple(a*b*.5 for a,b in zip(vec,(width,height,depth))))
                normals.append(tuple(sign if k==axis else 0 for k in range(3)))
            faces.extend([(start,start+1,start+2),(start,start+2,start+3)])
    lib.add(name,points,normals,faces,color,rough=rough)


class Assembly:
    """Group basic solids by colour into a single named prop. Coordinates are in metres."""
    def __init__(self):
        self.groups = {}

    def add(self, _, xyz, normals, triangles, color, metal=0, rough=.8):
        p, n, t = self.groups.setdefault(color, ([], [], []))
        origin, scale, forward = self.pose
        first = len(p)
        for point, normal in zip(xyz, normals):
            x, y, z = [a*b for a, b in zip(point, scale)]
            if forward:
                x, y, z = x, z, -y
                normal = (normal[0], normal[2], -normal[1])
            p.append((origin[0]+x, origin[1]+y, origin[2]+z))
            n.append(normal)
        t.extend(tuple(first+i for i in face) for face in triangles)

    def box(self, at, size, color):
        self.pose = at, (1,1,1), False
        cuboid(self, "", *size, color)

    def drum(self, at, radius, height, color, forward=False, sides=24):
        self.pose = at, (radius, height, radius), forward
        cylinder(self, "", sides, color)

    def ball(self, at, size, color, sides=16, invert=False):
        from math import cos, sin, pi
        rings = sides//2
        p, n, t = [], [], []
        for j in range(rings+1):
            a = (j/rings-.5)*pi
            for i in range(sides):
                b = i*2*pi/sides
                v = sin(b)*cos(a), sin(a), cos(b)*cos(a)
                p.append(tuple(x*d*.5 for x,d in zip(v,size)))
                normal = tuple(x/d for x,d in zip(v,size))
                length = sum(x*x for x in normal)**.5
                n.append(tuple(x/length*(-1 if invert else 1) for x in normal))
                if j:
                    h, k = (j-1)*sides+i, (j-1)*sides+(i+1)%sides
                    if j > 1:
                        t.append((h,k,k+sides))
                    if j < rings:
                        t.append((h,k+sides,h+sides))
        self.pose = at, (1,1,1), False
        self.add("",p,n,[face[::-1] for face in t] if invert else t,color)

    def save(self, lib, name, **material):
        for color, (points, normals, faces) in self.groups.items():
            lib.add(name, points, normals, faces, color, **material)


# This exercises the optional Unity importer with no external artwork.
def mesh_tests(path):
    for stride, fmt in [(24,0),(48,1)]:
        raw = (struct.pack('<6f', 1,2,3,4,5,6) + bytes(stride-24))*3
        index = struct.pack('<3I' if fmt else '<3H',0,1,2)
        good = (f'm_VertexCount: 3\n_typelessdata: {raw.hex()}\nm_IndexFormat: {fmt}\n'
                f'm_IndexBuffer: {index.hex()}y\n')
        path.write_text(good)
        vertices, triangles = unity_mesh(path)
        assert len(vertices)==3 and vertices[-1][-1]==6 and triangles==[(0,1,2)]
        for invalid in [good.replace('Count: 3','Count: 5'), good.replace(f'Format: {fmt}','Format: 3'),
                        good.replace(index.hex()+'y','ff'+index.hex()[2:]+'y')]:
            path.write_text(invalid)
            try:
                unity_mesh(path)
            except ValueError:
                continue
            raise AssertionError('Bad mesh accepted')


if __name__ == '__main__':
    import tempfile
    with tempfile.TemporaryDirectory() as directory:
        mesh_tests(Path(directory)/'mesh.asset')
