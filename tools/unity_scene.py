"""Read expanded GameJam Unity scenes and prefabs at export time (PyYAML).

Keep positions and rotations in authoring space until the game chooses axes.
This is deliberately limited to serialized transforms and mesh references.
"""
from collections import defaultdict
from functools import lru_cache
from pathlib import Path
import re
import yaml

from motion import add, mul, rotate, unit


def objects(source, kinds):
    for part in Path(source).read_text().split('--- !u!')[1:]:
        header, body = part.split('\n', 1)
        kind = body.partition(':')[0]
        if kind in kinds:
            tag = int(header.split('&')[1].split()[0])
            yield tag, kind, yaml.load(body, Loader=getattr(yaml,'CSafeLoader',yaml.SafeLoader))[kind]


def references(assets, sources):
    wanted = set()
    for f in sources:
        wanted.update(re.findall(r'guid: (\w+)', f.read_text()))
    result = {}
    for meta in assets.rglob('*.meta'):
        with meta.open('rb') as f:
            guid = re.search(rb'^guid: (\w+)', f.read(256), re.M)
        if guid and guid[1].decode() in wanted:
            result[guid[1].decode()] = meta.with_suffix('')
    return result


class Scene:
    def __init__(self, source):
        self.transforms, self.names, self.mesh, self.materials = {}, {}, {}, {}
        self.children = defaultdict(list)
        names = {}
        for tag, kind, obj in objects(source, {'Transform','GameObject','MeshFilter','MeshRenderer'}):
            if kind=='GameObject':
                names[tag] = obj['m_Name']
                continue
            handle = obj['m_GameObject']['fileID']
            if kind=='Transform':
                self.transforms[tag] = obj
                self.children[obj['m_Father']['fileID']].append(tag)
            elif kind=='MeshFilter':
                self.mesh[handle] = obj['m_Mesh']
            else:
                self.materials[handle] = obj['m_Materials']
        for tag,t in self.transforms.items():
            self.names[tag] = names[t['m_GameObject']['fileID']]

    def path(self, tag):
        while tag:
            yield tag
            tag = self.transforms[tag]['m_Father']['fileID']

    def meshes(self):
        for tag,t in self.transforms.items():
            node = t['m_GameObject']['fileID']
            if node in self.mesh:
                yield tag, self.mesh[node], self.materials[node]

    @lru_cache(maxsize=16384)
    def pose(self, tag, root=0):
        if tag==root:
            return (0,0,0), (0,0,0,1), (1,1,1)
        transform = self.transforms[tag]
        parent = transform['m_Father']['fileID']
        at, q, scale = self.pose(parent, root)
        point = self.point(transform['m_LocalPosition'].values(), (at,q,scale))
        rot = unit(mul(q,tuple(transform['m_LocalRotation'].values())))
        size = tuple(a*b for a,b in zip(scale,transform['m_LocalScale'].values()))
        return point, rot, size

    @staticmethod
    def point(vertex, pose):
        at, q, scale = pose
        return add(at,rotate(q,tuple(a*b for a,b in zip(vertex,scale))))
