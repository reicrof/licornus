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
    binary = raw[end+8:]
    nodes = doc['nodes']
    joints = doc['skins'][0]['joints']
    nodes[0]['children'].append(len(nodes))
    joints.append(len(nodes))
    nodes.append(dict(name='UnrelatedJoint'))
    # Permute the glTF nodes while retaining the exact skin and hierarchy.
    def reverse(index):
        return len(nodes)-1-index
    for animation in doc['animations']:
        for channel in animation['channels']:
            target_node = channel['target']
            target_node['node'] = reverse(target_node['node'])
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


def check_walk(exe, app, game):
    # Test the host with a disposable manifest. No game needs a body-specific asset list.
    manifest = game/'game.json'
    original = manifest.read_bytes()
    spec = json.loads(original)
    declared = spec['requires']['assets']
    animations = app/'assets/animations'
    female = animations/'walk_f.clip'
    saved = female.read_bytes() if female.exists() else None
    rig = app/'assets/characters/humanoid.glb'
    baked = rig.read_bytes()

    def check(assets, expected, query='walk'):
        spec['requires']['assets'] = declared + assets
        manifest.write_text(json.dumps(spec))
        out = run(exe, '--test', LC_ONLY=game.name, LC_CHECK_CLIP=query)
        for fit, name in enumerate(expected):
            for seat in (0, 1):
                assert f'Fit {fit} seat {seat} {query} -> {name}\n' in out, out
    try:
        check(['animations.walk'], ('walk', 'walk_f'))
        check(['animations.walk'], ('unbound', 'unbound'), 'walk_f')
        check(['animations.walk_f', 'animations.walk'], ('walk', 'walk_f'))
        check(['animations.walk_f'], ('walk_f', 'walk_f'), 'walk_f')
        local = game/'assets/animations/walk.clip'
        shutil.copy2('assets/animations/walk.clip', local)
        check(['local.walk'], ('walk', 'walk'))
        local.unlink()
        female.unlink(missing_ok=True)
        check(['animations.walk'], ('walk', 'walk_f'))
        # Keep the fixture a valid GLB while removing a shared animation ID.
        renamed = baked.replace(b'"name":"walk_f"', b'"name":"walk_x"')
        assert renamed != baked
        rig.write_bytes(renamed)
        check(['animations.walk'], ('walk', 'walk'))
        if saved:
            female.write_bytes(b'bad animation')
            check(['animations.walk'], ('walk', 'walk'))
    finally:
        rig.write_bytes(baked)
        if saved:
            female.write_bytes(saved)
        manifest.write_bytes(original)


def suite(tmp):
    print(run(sys.executable, 'tests/animations.py').strip(), flush=True)
    pregame = tmp / ('pregame' + EXT)
    run('zig', 'cc', '-std=c11', '-Iinclude', 'src/pregame.c', 'tests/pregame.c', '-lm', '-o', pregame)
    print(run(pregame).strip(), flush=True)
    audio = tmp / ('audio' + EXT)
    # Use the same engine headers as the packaged host without opening a device.
    audio_sdk = Path(os.environ.get('FIELDWORK_SDK', ROOT/'build'/('fw-network-windows' if WIN else 'fw-network-linux')/'engine'))
    run('zig', 'cc', '-std=c11', '-Iinclude', '-I'+str(audio_sdk/'include'),
        'src/audio.c', 'tests/audio.c', '-lm', '-o', audio)
    print(run(audio).strip(), flush=True)
    for unit in [Path('tests/controller.c'), *sorted(Path('games').glob('*/tests.c'))]:
        binary = tmp / ('rules_' + unit.parent.name + EXT)
        run('zig', 'cc', '-std=c11', '-Iinclude', 'src/runtime.c', unit, '-o', binary, '-lm')
        run(binary)
    print('PASS  Game rule tests', flush=True)
    print(run(sys.executable, 'tests/network.py', '--unit').strip(), flush=True)
    app = tmp / 'app'
    shutil.copytree(build/'app', app, ignore=shutil.ignore_patterns('installed'))
    installed = app / 'installed'
    installed.mkdir()
    exe = app / ('licornus'+EXT)
    check = build / ('check'+EXT)
    shared_names = sorted(p.stem for p in Path('assets/animations').glob('*.clip'))
    rig = app/'assets/characters/humanoid.glb'
    assert run(check, rig, '--animations').splitlines() == shared_names
    assert sorted(p.stem for p in (app/'assets/animations').glob('*.clip')) == (shared_names if args.dev else [])
    print('PASS  Shared motions baked once, separate game clips and development sources', flush=True)
    print(run(sys.executable,'tests/pregame_manifest.py',build/('check'+EXT)).strip(),flush=True)
    from pregame_integration import check as pregame_check
    pregame_check(app, build, run, args.render)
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
    for game in (app/'bundled/quick_tap', neon):
        check_walk(exe, app, game)
    print('PASS  Body-specific walks, declared overrides and missing variants in both installation modes', flush=True)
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
    assert 'Studio stand up: exact handoff' in studio, studio
    print('PASS  Studio clips, settling, stand up, collider removal, independent motion and expiry', flush=True)
    recovery = run(exe, '--recovery-test', LICORNUS_PROFILE=str(tmp/'recovery.sav'))
    assert 'Shared recovery handoff' in recovery, recovery
    print('PASS  Shared recovery, interrupted falls, injuries, review seeks and restore', flush=True)
    if args.render:
        standup = run(exe, '--smoke', LC_STANDUP='1', LICORNUS_EXPORT_DIR=str(tmp/'standup'))
        assert 'Stand up toolbar smoke passed' in standup, standup
        print('PASS  Stand up toolbar, pause, speed, resume and reset', flush=True)
        for game in ['quick_tap','dawnstone_keep']:
            assert 'Illustrated tutorial viewport' in run(exe,'--smoke',LC_TUTORIAL_VIEW=game,LC_TUTORIAL_SCROLL='1')
        for game in ['playground', 'playground-recovery', 'quick_tap', 'dawnstone_keep', 'neon_rash']:
            check_rewind = run(exe, '--smoke', LC_REWIND_TEST=game, LICORNUS_PROFILE=str(tmp/'rewind.sav'))
            assert 'Live rewind passed for ' + game in check_rewind, check_rewind
        print('PASS  Live rewind, resimulation and branching in bundled and installed games', flush=True)
        base = (app/'assets/characters/humanoid.glb').read_bytes()
        probe = tmp/'reload'
        probe.mkdir()
        reload_log = run(exe, '--smoke', LC_STUDIO='1', LC_STUDIO_RELOAD='1', LICORNUS_EXPORT_DIR=str(probe))
        assert 'Model Studio animation reload passed' in reload_log, reload_log
        print('PASS  Live animation changes, invalid edits, paused and playing transport', flush=True)
        output = run(exe, '--smoke', LC_STUDIO='1', LICORNUS_EXPORT_DIR=str(export))
        assert 'Model Studio smoke passed' in output, output
        glb = (export/'humanoid.glb').read_bytes()
        doc = json.loads(glb[20:20+struct.unpack_from('<I', glb, 12)[0]])
        assert [a['name'] for a in doc['animations']] == shared_names + ['button_press', 'ride']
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
                      dict(preview=1), dict(min=valid['max'] + 1),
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
