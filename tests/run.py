"""Use disposable app copies. Never touch an installed package or the real save."""
import argparse
import json
import os
import re
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import wave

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
parser.add_argument('--secondary-only', action='store_true',
                    help='Run secondary geometry, controls and physics checks without arcade games')
args = parser.parse_args()
build = args.build.resolve()
env = {k: v for k, v in os.environ.items() if not k.startswith(('LC_', 'LICORNUS_'))}
env.update(FW_TEST_OFFSCREEN='1', SDL_AUDIO_DRIVER='dummy', LC_SECONDARY_CAGE='0')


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
    print(run(sys.executable, 'tests/secondary_mesh.py').strip(), flush=True)
    shape_test = tmp / ('secondary_shapes' + EXT)
    run('zig', 'cc', '-std=c11', 'src/secondary_shape.c', 'tests/secondary_shapes.c', '-o', shape_test, '-lm')
    for fit in (0, 1):
        print(run(shape_test, f'assets/characters/body0_{fit}.part',
                  f'assets/characters/body0_{fit}.sizes', str(fit)).strip(), flush=True)
    if not args.secondary_only:
        for unit in [Path('tests/controller.c'), *sorted(Path('games').glob('*/tests.c'))]:
            binary = tmp / ('rules_' + unit.parent.name + EXT)
            run('zig', 'cc', '-std=c11', '-Iinclude', 'src/runtime.c', unit, '-o', binary, '-lm')
            run(binary)
        print('PASS  Game rule tests', flush=True)
    app = tmp / 'app'
    shutil.copytree(build/'app', app, ignore=shutil.ignore_patterns('installed'))
    installed = app / 'installed'
    installed.mkdir()
    exe = app / ('licornus'+EXT)
    check = build / ('check'+EXT)
    secondary = run(exe, "--secondary-test")
    assert "Secondary preview passed" in secondary and "Secondary size controls passed" in secondary, secondary
    assert "Secondary tuning controls passed" in secondary, secondary
    print("PASS  Both secondary rigs, size sliders, pose application and fixed-step simulation", flush=True)
    sag = []
    for female_size, male_size in ((.3,.6),(.6,1),(1,1.5)):
        report = run(exe, '--secondary-test', LC_SECONDARY_MODE='3', LC_SECONDARY_TICKS='480',
                     LC_SECONDARY_FEMALE_SIZE=str(female_size), LC_SECONDARY_MALE_SIZE=str(male_size))
        match = re.search(r'sag female ([\d.-]+) cm, male ([\d.-]+) cm', report)
        assert match, report
        sag.append(tuple(map(float, match.groups())))
    for fit in range(2):
        assert 0 < sag[0][fit] < sag[1][fit] < sag[2][fit] < 8, sag
        assert sag[2][fit] > sag[1][fit] + .3, sag
    sway = run(exe, '--secondary-test', LC_SECONDARY_MODE='4', LC_SECONDARY_TICKS='480')
    match = re.search(r'Secondary cloth: sideways female ([\d.-]+) cm, male ([\d.-]+) cm', sway)
    assert match and 4 < float(match.group(2)) < 12, sway
    baseline_side = tuple(map(float, match.groups()))
    for value in (0, 2):
        report = run(exe, '--secondary-test', LC_SECONDARY_MODE='3', LC_SECONDARY_TICKS='480',
                     LC_SECONDARY_FEMALE_GRAVITY=str(value), LC_SECONDARY_MALE_GRAVITY=str(value))
        match = re.search(r'sag female ([\d.-]+) cm, male ([\d.-]+) cm', report)
        assert match, report
        for fit, drop in enumerate(map(float, match.groups())):
            assert abs(drop) < .1 if value == 0 else (sag[2][0] if fit == 0 else sag[1][1]) * 1.2 < drop < 8, report
        report = run(exe, '--secondary-test', LC_SECONDARY_MODE='4', LC_SECONDARY_TICKS='480',
                     LC_SECONDARY_FEMALE_SIDE=str(value), LC_SECONDARY_MALE_SIDE=str(value))
        match = re.search(r'Secondary cloth: sideways female ([\d.-]+) cm, male ([\d.-]+) cm', report)
        assert match, report
        for fit, amount in enumerate(map(float, match.groups())):
            assert amount < .1 if value == 0 else baseline_side[fit] + .3 < amount < 20, report
    print('PASS  Independent gravity and side-to-side sliders: pointer/key controls, zero and maximum response', flush=True)
    for mode in (3, 1, 4):
        report = run(exe, '--secondary-test', LC_SECONDARY_MODE=str(mode), LC_SECONDARY_TICKS='480',
                     LC_SECONDARY_FEMALE_SIZE='1', LC_SECONDARY_MALE_SIZE='1.5',
                     LC_SECONDARY_FEMALE_GRAVITY='10', LC_SECONDARY_MALE_GRAVITY='10',
                     LC_SECONDARY_FEMALE_SIDE='2', LC_SECONDARY_MALE_SIDE='2')
        assert 'Secondary preview passed' in report and 'effective gravity 40.00 / 40.00 m/s2' in report, report
        if mode == 3:
            match = re.search(r'sag female ([\d.-]+) cm, male ([\d.-]+) cm', report)
            assert match, report
            assert all(sag[2][fit] + .5 < drop < 20 for fit, drop in enumerate(map(float, match.groups()))), report
    print('PASS  1000% gravity at both model size maxima: settling, jumping and sideways motion', flush=True)
    print('PASS  Visible cloth sway and increasing settled weight across each model size range', flush=True)
    cage_sag = []
    for female_size, male_size in ((.3,.6),(.6,1),(1,1.5)):
        report = run(exe, '--secondary-test', LC_SECONDARY_CAGE='1', LC_SECONDARY_VALIDATE='1',
                     LC_SECONDARY_MODE='3', LC_SECONDARY_TICKS='240',
                     LC_SECONDARY_FEMALE_SIZE=str(female_size), LC_SECONDARY_MALE_SIZE=str(male_size))
        assert 'Secondary cage controls passed' in report and 'points 24 / 12' in report, report
        match = re.search(r'sag female ([\d.-]+) cm, male ([\d.-]+) cm', report)
        assert match, report
        cage_sag.append(tuple(map(float, match.groups())))
        strain = re.search(r'surface strain ([\d.]+) / ([\d.]+)', report)
        # The fitted cage must retain visible ordinary-gravity motion.
        assert strain and float(strain.group(1)) > .25, report
        binding = re.search(r'fit error ([\d.]+) / ([\d.]+) mm; end mass ([\d.]+)x / ([\d.]+)x; '
                            r'middle sag ([\d.-]+) / ([\d.-]+) cm; end sag ([\d.-]+) / ([\d.-]+) cm', report)
        assert binding, report
        female_fit, male_fit, female_mass, male_mass, female_mid, male_mid, female_end, male_end = map(float, binding.groups())
        assert female_fit < 15 and male_fit < 22, report
        assert abs(female_mass - 1.375) < .01 and abs(male_mass - 3) < .01, report
        assert .35 * female_end < female_mid < .96 * female_end and female_mid > 0, report
        assert male_end > male_mid > 0, report
        layout = re.search(r'free points 16 / 8; male axis ([\d.-]+) ([\d.-]+) ([\d.-]+); '
                           r'minimum middle sag ([\d.-]+) / ([\d.-]+) cm; root drift ([\d.-]+) / ([\d.-]+) mm', report)
        assert layout, report
        axis_x, axis_y, axis_z, female_min, male_min, female_root, male_root = map(float, layout.groups())
        assert abs(axis_x) < .01 and -.5 < axis_y < 0 and axis_z > .85, report
        assert female_min > .35 * female_mid and male_min > 0, report
        assert female_root < .001 and male_root < .001, report
        mass = re.search(r'Secondary size physics: mass ([\d.]+)% / ([\d.]+)%; gravity ([\d.]+) / ([\d.]+)', report)
        assert mass, report
        female_mass, male_mass, female_g, male_g = map(float, mass.groups())
        assert abs(female_mass - 100 * female_size**3) < .1 and abs(male_mass - 100 * male_size**3) < .1, report
        assert female_g == 4 and male_g == 4, report
    for fit in range(2):
        assert 0 < cage_sag[0][fit] < cage_sag[1][fit] < cage_sag[2][fit] < 10, cage_sag
    landing = run(exe, '--secondary-test', LC_SECONDARY_CAGE='1', LC_SECONDARY_VALIDATE='1',
                  LC_SECONDARY_MODE='1', LC_SECONDARY_TICKS='180')
    peaks = re.search(r'landing response: female ([\d.-]+) / ([\d.-]+) cm; '
                      r'male ([\d.-]+) / ([\d.-]+) cm surface/cage', landing)
    assert peaks, landing
    # The surface must follow the weighted cage through landing, rather than
    # having a steep attachment mask silently suppress most of its motion.
    female_cloth, female_end, male_cloth, male_end = map(float, peaks.groups())
    # Measure the largest actual surface response over the landing window.
    # A single frame can fall on a zero crossing after a cage geometry change.
    # Require visible follow-through aligned with the cage at that same instant.
    assert female_cloth * female_end > 0 and abs(female_cloth) > .55 * abs(female_end) > .5, landing
    assert male_cloth * male_end > 0 and abs(male_cloth) > .2 * abs(male_end) > .2, landing
    for mode in (0, 1, 2, 3, 4):
        for female_size, male_size, gravity, side in ((.3,.6,0,0),(1,1.5,10,2)):
            report = run(exe, '--secondary-test', LC_SECONDARY_CAGE='1', LC_SECONDARY_VALIDATE='1',
                         LC_SECONDARY_MODE=str(mode), LC_SECONDARY_TICKS='240',
                         LC_SECONDARY_FEMALE_SIZE=str(female_size), LC_SECONDARY_MALE_SIZE=str(male_size),
                         LC_SECONDARY_FEMALE_GRAVITY=str(gravity), LC_SECONDARY_MALE_GRAVITY=str(gravity),
                         LC_SECONDARY_FEMALE_SIDE=str(side), LC_SECONDARY_MALE_SIDE=str(side))
            assert 'Secondary cage: active' in report and 'Secondary preview passed' in report, report
            if mode == 3 and gravity == 0:
                match = re.search(r'minimum middle sag ([\d.-]+)', report)
                assert match and abs(float(match.group(1))) < .02, report
    report = run(exe, '--secondary-test', LC_SECONDARY_CAGE='1', LC_SECONDARY_VALIDATE='1',
                 LC_SECONDARY_TICKS='240', LC_SECONDARY_SIZE_SWEEP='1', LC_SECONDARY_TOGGLE_SWEEP='1')
    assert 'Secondary preview passed' in report, report
    print('PASS  Fitted deformation cages: heavier ends, two-cell male cage, comparison toggle, tuning extremes and live resizing', flush=True)
    if args.secondary_only:
        return

    catalog = run(exe, '--catalog')
    bundled_games = sum(json.loads(p.read_text()).get('role') != 'studio' for p in (app/'bundled').glob('*/game.json'))
    assert bundled_games >= 2 and f'Catalog: {bundled_games} games' in catalog and catalog.count('available') == bundled_games, catalog
    for spec in [Path('sounds.json'), *Path('games').glob('*/sounds.json')]:
        audio_spec = json.loads(spec.read_text())
        names = set(audio_spec['effects'])
        folder = (app if spec.parent == Path('.') else app/'bundled'/spec.parent.name)/'assets/audio'
        for name in names:
            with wave.open(str(folder/(name+'.wav'))) as audio:
                assert (audio.getframerate(), audio.getnchannels(), audio.getsampwidth()) == (48000, 1, 2)
                assert any(audio.readframes(audio.getnframes())), name
    print('PASS  Packaged game effects contain non-silent mono 48 kHz PCM', flush=True)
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
    run(exe, '--controls-test', LC_ONLY='neon_rash', LICORNUS_PROFILE=str(tmp/'bindings.sav'))
    records = []
    for duration in [0, 15, 240]:
        output = tmp/f'replay-{duration}'
        run(exe, '--test', LC_ONLY='dawnstone_keep', LC_PAUSE=str(duration), LC_RECORD=str(output))
        records.append(output.read_bytes())
    assert records[0] == records[1] == records[2]
    print('PASS  Overlapping actions, saved swaps, pause, focus and identical replay scenes', flush=True)
    for count in ['1', '11']:
        out = run(exe, '--test', LC_BOTS=count)
        assert out.count('Finished') == bundled_games + 1 and 'replay 0 frames' not in out, out
        print(out.strip(), flush=True)
    export = tmp/'exports'
    # Same 30-character prefix, identical leaf name and long owner IDs.
    clones = []
    for suffix in ['first','second']:
        clone = installed / ('long_owner_' + 'a'*25 + suffix)
        shutil.copytree(neon,clone)
        spec = clone/'game.json'
        spec.write_text(json.dumps(dict(json.loads(spec.read_text()), id=clone.name)))
        shutil.copy2(clone/'assets/animations/ride.clip',clone/'assets/animations/ride_with_an_extra_long_name.clip')
        clones.append(clone)
    studio = run(exe, '--studio-test', LICORNUS_EXPORT_DIR=str(export))
    for clone in clones:
        shutil.rmtree(clone)
    assert 'Post-impulse height' in studio and 'Physical separation' in studio, studio
    assert 'Moving and paused hand separation' in studio, studio
    print('PASS  Studio clips, settling, collider removal, independent motion and expiry', flush=True)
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
        floor = run(exe, '--smoke', LC_PLAYGROUND='1', LICORNUS_EXPORT_DIR=str(tmp/'floor'))
        assert 'Playground smoke passed' in floor, floor
        print('PASS  Studio colliders, Playground solo, bots, laser, reset and return', flush=True)
        laser = run(exe, '--smoke', LC_LASER='1', LICORNUS_EXPORT_DIR=str(tmp/'laser'))
        assert 'Laser smoke passed' in laser, laser
        print('PASS  Laser, detached part impulses, floor marks, reset and return to Home via Back, F6 and Esc', flush=True)
        run(exe, '--smoke', LC_CAP='1')
        run(exe, '--smoke', LC_THEMES='1')
        run(exe, '--smoke', LC_LOOKS='1')
        flow = run(exe, '--smoke', LC_FLOW='1', LICORNUS_PROFILE=str(tmp/'practice.sav'))
        assert 'Practice, openings and fall playback passed' in flow, flow
        moving = run(exe, '--smoke', LC_WIND='1', LICORNUS_PROFILE=str(tmp/'wind.sav'))
        assert 'Tackle wind and moving release passed' in moving, moving
        print('PASS  Tackle wind and moving release of body and limb', flush=True)
        blood = app/'assets/effects/blood.png'
        sheet = blood.read_bytes()
        blood.unlink()
        bare = run(exe, '--smoke', LC_FLOW='1', LC_NO_BLOOD='1', LICORNUS_PROFILE=str(tmp/'bare.sav'))
        assert 'Practice, openings and fall playback passed' in bare, bare
        run(exe, '--smoke', LC_LASER='1', LICORNUS_EXPORT_DIR=str(tmp/'bare-laser'))
        blood.write_bytes(sheet)
        print('PASS  Ground decals, replay seek, rewind and missing optional blood sheet', flush=True)
        for spec in Path('games').glob('*/sounds.json'):
            game = json.loads((spec.parent/'game.json').read_text())
            sources = [line[1:] for line in run(check, spec.parent/'game.json', '--resolve', game['id']).splitlines()]
            cues = [id for id in sources if id.startswith('sound.')]
            assert f"Loaded {len(cues)} cues for {game['title']}" in flow, flow
        print('PASS  Swatches, Quick Play, live roster, intro skip and recorded falls', flush=True)
        for fit in ('1', '2'):
            run(exe, '--smoke', LC_FITTING=fit)
        print('PASS  Both helmets, all beard and moustache styles on both fits', flush=True)
        run(exe, '--smoke', LC_MENU_TEST='1', LICORNUS_PROFILE=str(tmp/'refresh.sav'))
        run(exe, '--smoke', LC_MENU_TEST='1', LC_ACTION_GAME='neon_rash', LICORNUS_PROFILE=str(tmp/'menu.sav'))
        print('PASS  Pointer capture, Unicode name edit and cancellation, theme, paused settings', flush=True)
        output = run(exe, '--smoke', LC_FACES='1', LICORNUS_EXPORT_DIR=str(tmp/'face-preview'))
        assert 'Previewed 18 expressions on both heads' in output and 'unavailable' not in output, output
        print('PASS  All 36 expression previews rendered in Studio', flush=True)
        decals = tmp/'decals.cfg'
        source = app/'assets/characters/decals.cfg'
        original = source.read_bytes()
        decals.write_bytes(original)
        output = run(exe, '--smoke', LC_DECALS='1', LICORNUS_DECALS=str(decals),
                     LICORNUS_EXPORT_DIR=str(tmp/'decal-preview'))
        assert 'Decal editor smoke passed' in output, output
        assert decals.read_bytes() != original and source.read_bytes() == original
        assert b'face 0 1.499 0.123 0.335056 0.35088 0.21 0 1' in decals.read_bytes().splitlines()
        assert 'invalid' not in run(exe, '--catalog', LICORNUS_DECALS=str(decals))
        decals.write_text('licornus-decals 1\nface nan')
        assert 'Using default decals' in run(exe, '--catalog', LICORNUS_DECALS=str(decals))
        assert (app/'assets/characters/humanoid.glb').read_bytes() == base
        print('PASS  Material decal editing, save, relaunch and corrupt-file recovery', flush=True)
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
    broken = json.loads(manifest.read_text())
    broken['requires']['parts'].append('missing_wheel')
    manifest.write_text(json.dumps(broken))
    assert 'missing_wheel' in run(exe, '--test', LC_ONLY='neon_rash', error=not args.dev)
    assert 'Finished quick_tap' in run(exe,'--test',LC_ONLY='quick_tap')
    manifest.write_text(json.dumps(saved))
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
    manifest.write_text(json.dumps(saved))
    for folder in [neon, app/'bundled/quick_tap']:
        path = folder/'game.json'
        original = path.read_bytes()
        valid = json.loads(original)
        for patch in [dict(title=''), dict(optionalAssets=['characters.humanoid']),
                      dict(optionalAssets=['animations.idle']), dict(optionalAssets=['local.idle']),
                      dict(distribution='other'), dict(role='other'), dict(input={'look':'wrong'}),
                      dict(input={'look':'drag','secondary':'action'}), dict(input={'primary':'wrong'}),
                      dict(preview=1), dict(min=13),
                      dict(requires=dict(valid['requires'], features=['unknown']))]:
            path.write_text(json.dumps(dict(valid, **patch)))
            run(check, path, '--manifest', folder.name, error=True)
            assert f'{folder.name} available' not in run(exe, '--catalog')
        path.write_text('{"title":"ignored",' + json.dumps(valid)[1:])
        run(check, path, '--manifest', folder.name, error=True)
        assert f'{folder.name} available' not in run(exe, '--catalog')
        path.write_bytes(original)
        run(check, path, '--manifest', folder.name)
        assert f'{folder.name} available' in run(exe, '--catalog')
    manifest.write_text('{"bad":')
    assert 'Invalid manifest' in run(exe, '--catalog')
    neon.rename(package)
    (installed/'quick_tap').mkdir()
    assert 'Duplicate game quick_tap' in run(exe, '--catalog')
    (installed/'quick_tap').rmdir()
    print('PASS  Native refresh, rig permutation and addition, invalid clips, props and manifests', flush=True)
    # Deliberately invalid native files prove the catalog never executes any game code.
    saved['requires']['assets'] = ['characters.humanoid']
    saved['requires'].pop('parts',None)
    for number in range(400 - bundled_games):
        folder = installed / f'example_{number}'
        folder.mkdir()
        (folder/'game.json').write_text(json.dumps(dict(saved, id=folder.name)))
        (folder/LIB).write_bytes(b'catalog only')
    assert 'Selected 400 unique' in run(exe, '--scale')
    assert 'Champion' in run(exe, '--party')
    shutil.rmtree(installed)
    installed.mkdir()
    assert f'Catalog: {bundled_games} games' in run(exe, '--catalog')
    print('PASS  400 manifests, unique selection, refill, failed native activation, removal', flush=True)


with tempfile.TemporaryDirectory() as folder:
    suite(Path(folder))
