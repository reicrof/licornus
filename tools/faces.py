"""Import the GameJam2026 Unity catalog and bake expression ink for the shared head."""
from pathlib import Path
import argparse
import json
import os
import re
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root))
from build import COMMON, DEFAULT_SDK, NATIVE_WINDOWS, libs, run

os.chdir(root)
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('source', type=Path)
parser.add_argument('--sdk', type=Path, default=DEFAULT_SDK)
args = parser.parse_args()
assets = args.source.resolve()/'Assets'
res = assets/'Resources'
library = (res/'AvatarExpressions.asset').read_text()
sources = {}
for folder in (res, assets/'MiniGames/ToadLight/Shared/Resources'):
    for meta in folder.glob('*.png.meta'):
        guid = re.search(r'^guid: (\w+)', meta.read_text(), re.M)[1]
        sources[guid] = meta.with_suffix('')


def vector(cell, key):
    found = re.search(key+r': \{([^}]*)\}', cell)
    data = [float(x.split(':')[1]) for x in found[1].split(',')] if found else [0]*4
    return '{'+','.join(map(str, data))+'}'


entries = []
ids = set()
for cell in library.split('  - Id: ')[1:]:
    name = cell.splitlines()[0].strip()
    assert re.fullmatch('[a-z][a-z0-9_-]{0,30}', name) and name not in ids
    ids.add(name)
    guid = re.search(r'Atlas: .*guid: (\w+)', cell)[1]
    bounds = [float(re.search(r'^      '+k+r': (.*)', cell, re.M)[1])
              for k in ('x', 'y', 'width', 'height')]
    x, y, w, h = bounds
    assert 0 <= x and 0 <= y and w > 0 and h > 0 and x+w <= 1.00001 and y+h <= 1.00001
    values = [json.dumps(name), json.dumps(str(sources[guid])), '{'+','.join(map(str, bounds))+'}']
    entries.append('{'+','.join(values+[vector(cell, k) for k in ('IrisLeft','IrisRight','BrowRegion')])+',NULL}')
assert {'normal','smile','closed-smile'} <= ids
output = root/'assets/characters/faces'
output.mkdir(parents=True, exist_ok=True)
(root/'.cache').mkdir(exist_ok=True)
with tempfile.TemporaryDirectory() as folder:
    tmp = Path(folder)
    exe = tmp/('face_bake.exe' if NATIVE_WINDOWS else 'face_bake')
    (tmp/'expressions.inc').write_text(',\n'.join(entries))
    run(*COMMON, '-O2', '-Isrc', '-I'+str(tmp), '-I'+str(args.sdk/'include'),
        'tools/face_bake.c', 'src/face.c', 'src/palette.c', *libs(args.sdk, NATIVE_WINDOWS), '-o', exe)
    run(exe, res/'AvatarBrowMasks.png', res/'FacialHair.png')
print('Imported',len(entries),'expressions on both heads')
