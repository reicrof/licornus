"""Exercise cumulative native model saves in an isolated, disposable directory."""
import argparse
import json
import math
import os
from pathlib import Path
import struct
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root))
from build import COMMON, DEFAULT_SDK, NATIVE_WINDOWS, libs, run

os.chdir(root)
parser = argparse.ArgumentParser()
parser.add_argument('--sdk', type=Path, default=DEFAULT_SDK)
args = parser.parse_args()
os.environ.update(FW_TEST_OFFSCREEN='1', SDL_AUDIO_DRIVER='dummy')


def chunks(data):
    ident, version, length, size, typ = struct.unpack_from('<4sIII4s', data)
    assert (ident, version, length, typ) == (b'glTF', 2, len(data), b'JSON')
    binary = data[28+size:]
    assert struct.unpack_from('<I4s', data, 20+size) == (len(binary), b'BIN\0')
    return json.loads(data[20:20+size]), binary


def verify(base, output, paths):
    orig, body = chunks(base)
    doc, binary = chunks(output)
    assert binary.startswith(body)
    for key in ['meshes', 'materials', 'nodes', 'skins', 'textures', 'images']:
        assert doc[key] == orig[key], key
    assert len(doc['animations']) == len(paths)

    def floats(index, components):
        accessor = doc['accessors'][index]
        view = doc['bufferViews'][accessor['bufferView']]
        assert accessor['componentType'] == 5126
        assert view['byteLength'] == accessor['count'] * components * 4
        return struct.unpack_from('<%df' % (components * accessor['count']), binary, view['byteOffset'])

    for clip, source in zip(doc['animations'], paths):
        assert clip['name'] == source.stem
        lines = source.read_text().splitlines()
        duration, frames = lines[0].split()
        assert len(clip['channels']) == len(lines)-1
        for channel, line in zip(clip['channels'], lines[1:]):
            target = channel['target']
            row = line.split()
            translation = row[0] == '@translation'
            bone, parent, *xyzw = row[1:] if translation else row
            assert target['path'] == ('translation' if translation else 'rotation')
            assert doc['nodes'][target['node']]['name'] == bone
            sampler = clip['samplers'][channel['sampler']]
            times = floats(sampler['input'], 1)
            assert len(times) == max(2, int(frames))
            assert times[0] == 0 and math.isclose(times[-1], float(duration), abs_tol=1e-6)
            assert all(t < u for t, u in zip(times, times[1:]))
            rotations = floats(sampler['output'], 3 if translation else 4)
            expected = list(map(float, xyzw)) * (2 if frames == '1' else 1)
            assert len(rotations) == len(expected)
            assert all(abs(a-b) < .00001 for a, b in zip(expected, rotations))


def wardrobe_parts():
    folder = Path('assets/characters')
    def vertices(path):
        data = path.read_bytes()
        n, count = struct.unpack_from('<II', data)
        assert len(data) == 8+52*n+4*count and count%3 == 0, path
        return struct.iter_unpack('<8f4B4f', data[8:8+52*n])

    for fit in (0,1):
        # A lost UV channel in the source stride breaks positions and normals.
        parts = sorted(folder.glob(f'face{fit}_*.part'))
        assert parts
        for path in parts:
            for row in vertices(path):
                x,y,z = row[:3]
                assert abs(x)<.3 and 1<y<1.65 and 0<z<.32, path
                assert math.isclose(math.hypot(*row[3:6]), 1, abs_tol=.001), path
        # The authored boots point forward just like the casual rig.
        for outfit in (3,4):
            feet = [v[2] for v in vertices(folder/f'body{outfit}_{fit}.part') if v[1]<.15]
            assert max(feet)>-min(feet)
    # The arena shell must leave the face open.
    for x,y,z,*_ in vertices(folder/'helmet.part'):
        assert not (abs(x)<.115 and 1.435<y<1.58 and z>.14)
    # The cap moves with the head, clears the eyes and has a two-sided visor.
    cap = list(vertices(folder/'cap.part'))
    rig, _ = chunks((folder/'humanoid.glb').read_bytes())
    head = next(i for i,j in enumerate(rig['skins'][0]['joints']) if rig['nodes'][j]['name'] == 'Head')
    assert all(v[8] == head and v[12] == 1 and math.isclose(math.hypot(*v[3:6]), 1, abs_tol=.001)
               for v in cap)
    brim = [v for v in cap if v[2] > .24]
    assert min(v[1] for v in brim) > 1.56
    assert any(v[4] > .8 for v in brim) and any(v[4] < -.8 for v in brim)
    assert any(math.hypot(v[0], v[2]-.018) < .005 and v[1] > 1.74 for v in cap)
    print('PASS  Facial hair fits, western facing, open helmet and fitted cap')


wardrobe_parts()
with tempfile.TemporaryDirectory() as folder:
    tmp = Path(folder)
    exe = tmp / ('model_export.exe' if NATIVE_WINDOWS else 'model_export')
    run(*COMMON, '-Isrc', '-I'+str(args.sdk/'include'), 'tests/model_export.c',
        'src/animation.c', 'src/model_export.c', *libs(args.sdk, NATIVE_WINDOWS), '-o', exe)
    face_test = tmp/('faces.exe' if NATIVE_WINDOWS else 'faces')
    run(*COMMON, '-Isrc', '-I'+str(args.sdk/'include'), 'tests/faces.c',
        'src/face.c', 'src/palette.c', *libs(args.sdk, NATIVE_WINDOWS), '-o', face_test)
    model = Path('assets/characters/humanoid.glb')
    original = model.read_bytes()
    doc, binary = chunks(original)
    pbr = doc['materials'][0]['pbrMetallicRoughness']
    assert pbr.get('metallicFactor', 1) == pbr.get('roughnessFactor', 1) == 1
    texture = doc['textures'][pbr['metallicRoughnessTexture']['index']]
    view = doc['bufferViews'][doc['images'][texture['source']]['bufferView']]
    finish = tmp/'finishes.png'
    start = view['byteOffset']
    finish.write_bytes(binary[start:start+view['byteLength']])
    run(face_test, finish)
    print('PASS  Baked and live metal, trim, fabric, skin and linear dyes')
    print('PASS  Both face fits, isolated iris and brow dyes, stubble and neutral fallback')
    paths = sorted(Path('assets/animations').glob('*.clip'))
    paths += sorted(Path('games').glob('*/assets/animations/*.clip'))
    # Pass forward slashes to the C harness on both platforms.
    run(exe, model.as_posix(), tmp/'exports', *(p.as_posix() for p in paths))
    verify(original, (tmp/'exports'/model.name).read_bytes(), paths)
    assert original == model.read_bytes()
    assert not list((tmp/'exports').glob('*.tmp'))
    print('PASS  All tracks, timing, geometry, duplicate protection and concurrent edit checks')
