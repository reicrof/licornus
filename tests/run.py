"""Use disposable app copies. Never touch an installed package or the real save."""
import argparse
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
os.chdir(ROOT)
WIN = sys.platform == 'win32'
PLATFORM = 'windows-x64' if WIN else 'linux-x64'
EXT = '.exe' if WIN else ''
LIB = 'game.dll' if WIN else 'game.so'
parser = argparse.ArgumentParser()
parser.add_argument('build', type=Path, nargs='?', default=Path('build', PLATFORM + '-release'))
parser.add_argument('--dev', action='store_true')
parser.add_argument('--render', action='store_true')
args = parser.parse_args()
build = args.build.resolve()
env = {k: v for k, v in os.environ.items() if not k.startswith(('LC_', 'LICORNUS_'))}
env.update(FW_TEST_OFFSCREEN='1', SDL_AUDIO_DRIVER='dummy')


def run(*cmd, error=False, **extra):
    result = subprocess.run(cmd, env=dict(env, **extra), text=True, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, timeout=100)
    expected = 1 if error else 0
    if result.returncode != expected:
        raise AssertionError((cmd, result.returncode, result.stdout))
    return result.stdout


def extended_rig(rig, target):
    raw = rig.read_bytes()
    end = 20 + struct.unpack_from('<I', raw, 12)[0]
    doc = json.loads(raw[20:end])
    assert not doc.get('animations')
    binary = raw[end+8:]
    nodes = doc['nodes']
    joints = doc['skins'][0]['joints']
    nodes[0]['children'].append(len(nodes))
    joints.append(len(nodes))
    nodes.append(dict(name='UnrelatedJoint'))
    # Permute the glTF nodes while retaining the exact skin and hierarchy.
    def reverse(index):
        return len(nodes)-1-index
    nodes.reverse()
    for node in nodes:
        if 'children' in node:
            node['children'] = list(map(reverse, node['children']))
    doc['skins'][0]['joints'] = list(map(reverse, joints))
    doc['scenes'][0]['nodes'] = list(map(reverse, doc['scenes'][0]['nodes']))
    doc['accessors'][0]['count'] += 1
    doc['buffers'][0]['byteLength'] += 64
    split = doc['bufferViews'][0]['byteLength']
    doc['bufferViews'][0]['byteLength'] += 64
    for view in doc['bufferViews'][1:]:
        view['byteOffset'] += 64
    binary = binary[:split] + struct.pack('<16f', *(float(i%5 == 0) for i in range(16))) + binary[split:]
    data = json.dumps(doc, separators=(',', ':')).encode()
    data += b' ' * (-len(data) % 4)
    target.write_bytes(struct.pack('<4sIII4s', b'glTF', 2, 28+len(data)+len(binary), len(data), b'JSON')
                       + data + struct.pack('<I4s', len(binary), b'BIN\0') + binary)


def suite(tmp):
    print(run(sys.executable, 'tests/animations.py').strip(), flush=True)
    for unit in sorted(Path('games').glob('*/tests.c')):
        binary = tmp / ('rules_' + unit.parent.name + EXT)
        run('zig', 'cc', '-std=c11', '-Iinclude', unit, '-o', binary, '-lm')
        run(binary)
    print('PASS  Game rule tests', flush=True)
    app = tmp / 'app'
    shutil.copytree(build/'app', app, ignore=shutil.ignore_patterns('installed'))
    installed = app / 'installed'
    installed.mkdir()
    exe = app / ('licornus'+EXT)
    check = build / ('check'+EXT)
    catalog = run(exe, '--catalog')
    assert 'Catalog: 2 games' in catalog and catalog.count('available') == 2, catalog
    profile = str(tmp / 'player.sav')
    run(exe, '--profile', LICORNUS_PROFILE=profile, LC_WRITE_PROFILE='1')
    run(exe, '--profile', LICORNUS_PROFILE=profile)
    assert run(exe, '--wardrobe').count('Loaded') == 12
    selected = dict(LC_ONLY='quick_tap', LICORNUS_PROFILE=profile)
    run(exe, '--test', **selected, LC_BADGE='1')
    run(exe, '--test', **selected, LC_BADGE='1', LC_RELOAD='1')
    before = Path(profile).read_bytes()
    (app / 'assets/characters/body1_0.part').unlink()
    (app / 'assets/audio/tap.wav').unlink()
    out = run(exe, '--test', **selected)
    assert 'unavailable' in out and 'Finished quick_tap' in out and Path(profile).read_bytes() == before, out
    for name in ['characters/body1_0.part', 'audio/tap.wav']:
        shutil.copy2(build / 'app/assets' / name, app / 'assets' / name)
    print('PASS  Persistence, wardrobe, repeated achievements and missing optional assets', flush=True)
    for mode in range(3):
        out = run(exe, '--party', LC_MODE=str(mode))
        assert 'ranked highlights' in out, out
        assert 'Champion' in run(exe, '--party', LC_MODE=str(mode), LC_REMATCH='1', LC_ONLY='quick_tap')
    assert 'Champion' in run(exe, '--party', LC_NO_TRACK='1')
    print('PASS  Three selection modes, one-game rematches, replays and absent recorder', flush=True)
    package = tmp / 'neon_rash'
    shutil.copytree(build / 'packages/neon_rash', package)
    assert 'Installed and removed' in run(exe, '--refresh', LC_TEST_PACKAGE=str(package), LC_TEST_ID=package.name)
    neon = installed / package.name
    package.rename(neon)
    for count in ['1', '11']:
        out = run(exe, '--test', LC_BOTS=count)
        assert out.count('Finished') == 3 and 'replay 0 frames' not in out, out
        print(out.strip(), flush=True)
    export = tmp/'exports'
    studio = run(exe, '--studio-test', LICORNUS_EXPORT_DIR=str(export))
    assert 'Post-impulse height' in studio, studio
    print('PASS  Studio clip sampling, settling and repeated physics', flush=True)
    if args.render:
        base = (app/'assets/characters/humanoid.glb').read_bytes()
        output = run(exe, '--smoke', LC_STUDIO='1', LICORNUS_EXPORT_DIR=str(export))
        assert 'Model Studio smoke passed' in output, output
        glb = (export/'humanoid.glb').read_bytes()
        doc = json.loads(glb[20:20+struct.unpack_from('<I', glb, 12)[0]])
        assert [a['name'] for a in doc['animations']] == ['walk', 'idle']
        assert (app/'assets/characters/humanoid.glb').read_bytes() == base
        print('PASS  Studio inputs, GLB save, preview, physics and teardown', flush=True)
        run(exe, '--smoke')
        run(exe, '--smoke', LC_LOOKS='1')
        output = run(exe, '--smoke', LC_FACES='1', LICORNUS_EXPORT_DIR=str(tmp/'face-preview'))
        assert 'Previewed 18 expressions on both heads' in output and 'unavailable' not in output, output
        print('PASS  All 36 expression previews rendered in Studio', flush=True)
    rig = app / 'assets/characters/humanoid.glb'
    extended_rig(rig, tmp/'extra.glb')
    clip = neon / 'assets/animations/ride.clip'
    run(check, tmp/'extra.glb', 'test', clip)
    text = clip.read_text()
    for change, diagnostic in [('WrongBone RightHand', 'missing bone WrongBone'),
                               ('RightIndexProximal LeftHand', 'requires parent LeftHand')]:
        clip.write_text(text.replace('RightIndexProximal RightHand', change))
        assert diagnostic in run(check, rig, 'test', clip, error=True)
        out = run(exe, '--test', LC_ONLY='neon_rash', error=not args.dev)
        assert out.count(diagnostic) == 1 and 'neon_rash / ride / humanoid' in out, out
        assert 'Finished quick_tap' in run(exe, '--test', LC_ONLY='quick_tap')
    clip.unlink()
    assert 'ride' in run(exe, '--catalog')
    clip.write_text(text)
    prop = neon / 'assets/ion.glb'
    original = prop.read_bytes()
    prop.write_bytes(b'broken')
    assert 'Cannot load props' in run(exe, '--test', LC_ONLY='neon_rash', error=True)
    prop.write_bytes(original)
    manifest = neon / 'game.json'
    saved = json.loads(manifest.read_text())
    face = app/'assets/characters/faces/focused.png'
    original = face.read_bytes()
    face.unlink()
    assert 'Finished quick_tap' in run(exe, '--test', LC_ONLY='quick_tap')
    face.write_bytes(b'not a png')
    run(check, face, '--face', 'test', error=True)
    required = json.loads(manifest.read_text())
    required['optionalAssets'].remove('faces.focused')
    required['requires']['assets'].append('faces.focused')
    manifest.write_text(json.dumps(required))
    out = run(exe, '--test', LC_ONLY='neon_rash', error=not args.dev)
    assert 'focused' in out, out
    assert 'Finished quick_tap' in run(exe, '--test', LC_ONLY='quick_tap')
    face.write_bytes(original)
    manifest.write_text(json.dumps(saved))
    print('PASS  Optional face loss and invalid required native expression', flush=True)
    for patch, message in [({'platform': 'other'}, 'Requires other'), ({'manifestVersion': 2}, 'Expected manifest'),
                           ({'requires': {'licornusApi': 92}}, 'needs SDK 92')]:
        manifest.write_text(json.dumps(dict(saved, **patch)))
        assert message in run(exe, '--catalog')
    manifest.write_text('{"bad":')
    assert 'Invalid manifest' in run(exe, '--catalog')
    neon.rename(package)
    (installed/'quick_tap').mkdir()
    assert 'Duplicate game quick_tap' in run(exe, '--catalog')
    (installed/'quick_tap').rmdir()
    print('PASS  Native refresh, rig permutation and addition, invalid clips, props and manifests', flush=True)
    # Deliberately invalid native files prove the catalog never executes any game code.
    saved['requires']['assets'] = ['characters.humanoid']
    for number in range(398):
        folder = installed / f'example_{number}'
        folder.mkdir()
        (folder/'game.json').write_text(json.dumps(dict(saved, id=folder.name)))
        (folder/LIB).write_bytes(b'catalog only')
    assert 'Selected 400 unique' in run(exe, '--scale')
    assert 'Champion' in run(exe, '--party')
    shutil.rmtree(installed)
    installed.mkdir()
    assert 'Catalog: 2 games' in run(exe, '--catalog')
    print('PASS  400 manifests, unique selection, refill, failed native activation, removal', flush=True)


with tempfile.TemporaryDirectory() as folder:
    suite(Path(folder))
