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
    if count <= 0 or len(raw) not in (24 * count, 48 * count):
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

    def save(self, path):
        self.doc["buffers"] = [dict(byteLength=len(self.data))]
        raw = json.dumps(self.doc).encode()
        raw += b" "*(-len(raw)%4)
        path.write_bytes(struct.pack("<4sIII4s",b"glTF",2,28+len(raw)+len(self.data),len(raw),b"JSON")+
                         raw+struct.pack("<I4s",len(self.data),b"BIN\0")+self.data)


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
