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


with tempfile.TemporaryDirectory() as folder:
    tmp = Path(folder)
    exe = tmp / ('model_export.exe' if NATIVE_WINDOWS else 'model_export')
    run(*COMMON, '-Isrc', '-I'+str(args.sdk/'include'), 'tests/model_export.c',
        'src/animation.c', 'src/model_export.c', *libs(args.sdk, NATIVE_WINDOWS), '-o', exe)
    face_test = tmp/('faces.exe' if NATIVE_WINDOWS else 'faces')
    run(*COMMON, '-Isrc', '-I'+str(args.sdk/'include'), 'tests/faces.c',
        'src/face.c', *libs(args.sdk, NATIVE_WINDOWS), '-o', face_test)
    run(face_test)
    print('PASS  Both face fits, isolated iris and brow dyes, stubble and neutral fallback')
    paths = sorted(Path('assets/animations').glob('*.clip'))
    paths += sorted(Path('games').glob('*/assets/animations/*.clip'))
    # Pass forward slashes to the C harness on both platforms.
    model = Path('assets/characters/humanoid.glb')
    original = model.read_bytes()
    run(exe, model.as_posix(), tmp/'exports', *(p.as_posix() for p in paths))
    verify(original, (tmp/'exports'/model.name).read_bytes(), paths)
    assert original == model.read_bytes()
    assert not list((tmp/'exports').glob('*.tmp'))
    print('PASS  All tracks, timing, geometry, duplicate protection and concurrent edit checks')
