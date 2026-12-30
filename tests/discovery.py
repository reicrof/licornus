"""Rebuild clean source copies to exercise adding and removing complete game folders."""
from pathlib import Path
import argparse
import json
import os
import shutil
import subprocess
import tempfile
import sys
import zipfile

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
sys.path.insert(0, str(root))
from build import DEFAULT_SDK
parser.add_argument('--sdk', type=Path, default=DEFAULT_SDK)
sdk = parser.parse_args().sdk.resolve()
env = dict(os.environ, FW_TEST_OFFSCREEN='1', SDL_AUDIO_DRIVER='dummy', PYTHONDONTWRITEBYTECODE='1')
suffix = '.exe' if sys.platform == 'win32' else ''


def run(*args, reject=False, **variables):
    proc = subprocess.run(args, env=dict(env, **variables), cwd=work, text=True,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=180)
    if proc.returncode != int(reject):
        raise AssertionError((args, proc.stdout))
    return proc.stdout


with tempfile.TemporaryDirectory() as d:
    work = Path(d)
    for name in ['include', 'tools', 'src', 'assets', 'shaders']:
        shutil.copytree(root/name, work/name)
    shutil.copy2(root/'build.py', work)
    games = work/'games'
    games.mkdir()
    make = [sys.executable, 'build.py', '--sdk', sdk, '--host-sdk', sdk, '--out', 'product']
    app = work/'product/app'
    exe = app/('licornus'+suffix)
    tap = games/'quick_tap'
    shutil.copytree(root/'games/quick_tap', tap)
    studio = games/'playground'
    shutil.copytree(root/'games/playground', studio)
    source = work/'assets/characters/humanoid.glb'
    original_rig = source.read_bytes()
    probe = work/'assets/animations/bake_probe.clip'
    shutil.copy2(probe.with_name('idle.clip'), probe)
    run(*make, '--release')
    check = work/'product'/('check'+suffix)
    rig = app/'assets/characters/humanoid.glb'
    assert 'bake_probe' in run(check, rig, '--animations').splitlines()
    assert not list((app/'assets/animations').glob('*.clip'))
    probe.unlink()
    assert 'Catalog: 1 games' in run(exe, '--catalog')
    assert (app/'bundled/playground/game.json').is_file()
    assert not (app/'bundled/playground/assets').exists()
    # Package the Studio role both ways, then exercise install and removal without restarting.
    run(sys.executable,'product/sdk/package.py',studio,'--out','tools_out')
    # main() enters app at startup. Keep that exact working directory
    # across a rebuild and select shared and bundled clips like Studio does.
    previous = Path.cwd()
    try:
        os.chdir(app)
        run(*make,'--release','--external','playground')
        for clip in (Path('assets/characters/humanoid.glb'),
                     Path('bundled/quick_tap/assets/animations/button_press.clip')):
            assert clip.read_bytes() == (app/clip).read_bytes()
        assert not Path('bundled/playground').exists()
        assert 'bake_probe' not in run(check, rig, '--animations').splitlines()
        assert source.read_bytes() == original_rig
    finally:
        os.chdir(previous)
    print('PASS  Open Studio can read animations after a rebuild', flush=True)
    external = work/'product/packages/playground'
    for folder in [external,work/'tools_out/playground']:
        assert json.loads((folder/'game.json').read_text())['role']=='studio'
        assert 'Installed and removed playground' in run(exe,'--refresh', LC_TEST_ID='playground',
            LC_TEST_PACKAGE=str(folder), LC_TEST_STUDIO='1')
        assert 'Catalog: 1 games' in run(exe,'--catalog')
    place = app/'installed/playground'
    external.rename(place)
    assert 'Loaded studio playground' in run(exe,'--conformance')
    assert 'Playground smoke passed' in run(exe,'--smoke', LC_PLAYGROUND='1',
                                           LICORNUS_EXPORT_DIR=str(work/'studio_export'))
    installed = place/'game.json'
    original = installed.read_text()
    fixed = json.loads(original)
    fixed.update(studioTools=[],input=dict(look='off',primary='none'))
    installed.write_text(json.dumps(fixed))
    assert 'Fixed Studio tool passed' in run(exe,'--smoke',LC_PLAYGROUND='1',LC_FIXED_TOOL='1',
                                              LICORNUS_EXPORT_DIR=str(work/'studio_export'))
    installed.write_text(original)
    duplicate=app/'installed/extra_tool'
    shutil.copytree(place,duplicate)
    meta=json.loads((place/'game.json').read_text())
    (duplicate/'game.json').write_text(json.dumps(dict(meta,id='extra_tool')))
    report=run(exe,'--catalog')
    assert 'Catalog: 1 games' in report and 'Studio slot occupied' in report, report
    shutil.rmtree(duplicate)
    place.rename(external)
    studio.rename(work/'uninstalled')
    profile = str(work/'player')
    run(exe, '--profile', LICORNUS_PROFILE=profile, LC_WRITE_PROFILE='1')
    baseline = run(exe, '--test', LICORNUS_PROFILE=profile)
    # Standalone apps can store work in progress beside the executable.
    export = app/'exports/humanoid.glb'
    export.parent.mkdir()
    export.write_bytes(b'unpublished model')
    run(*make, '--release', '--external', 'quick_tap')
    assert export.read_bytes() == b'unpublished model'
    assert not (app/'bundled/playground').exists()
    print('PASS  Studio game installs separately from the catalog and removes with its folder', flush=True)
    assert 'Catalog: 0 games' in run(exe, '--catalog')
    package = work/'product/packages/quick_tap'
    run(exe, '--refresh', LC_TEST_ID='quick_tap', LC_TEST_PACKAGE=str(package))
    package.rename(app/'installed/quick_tap')
    assert run(exe, '--test', LICORNUS_PROFILE=profile) == baseline
    (app/'installed/quick_tap').rename(package)
    print('PASS  Identical Quick Tap result as the only bundled and only installed game', flush=True)
    walker = games/'walker'
    walker.mkdir()
    shutil.copy2(root/'tests/walker.c',walker/'game.c')
    info=dict(id='walker',title='Walker',instructions='Walk',controls='{primary} pick',version='1',
              manifestVersion=1,min=2,max=2,distribution='bundled',input=dict(primary='none'),
              requires=dict(licornusApi=6,features=['character.controller','skin.hits'],assets=[]))
    (walker/'game.json').write_text(json.dumps(info))
    run(*make,'--release')
    assert 'Practice skin hit passed' in run(exe,'--smoke',LC_SKIN_TEST='walker')
    base=run(exe,'--test',LC_ONLY='walker')
    run(*make,'--release','--external','walker')
    target=app/'installed/walker'
    (work/'product/packages/walker').rename(target)
    assert run(exe,'--test',LC_ONLY='walker')==base
    assert 'Practice skin hit passed' in run(exe,'--smoke',LC_SKIN_TEST='walker')
    shutil.rmtree(walker)
    shutil.rmtree(target)
    print('PASS  Minimal walking game and single-tick picking, bundled and installed',flush=True)
    for name in ('logos.png', 'decals.cfg'):
        path = work/'assets/characters'/name
        original = path.read_bytes()
        path.write_bytes(b'invalid')
        assert name in run(*make, '--release', reject=True)
        assert 'warning:' in run(*make)
        assert 'Finished quick_tap' in run(exe, '--test')
        path.write_bytes(original)
    print('PASS  Strict and tolerant decal asset validation', flush=True)
    manifest = tap/'game.json'
    original = manifest.read_text()
    bad = json.loads(original)
    bad['requires']['parts'].append('missing_cap')
    manifest.write_text(json.dumps(bad))
    assert 'missing required prop part missing_cap' in run(*make,'--release',reject=True)
    assert 'warning:' in run(*make)
    assert 'Finished quick_tap' in run(exe,'--test')
    manifest.write_text(original)
    print('PASS  Missing required prop node in a valid library, strict and tolerant builds',flush=True)
    clip = tap/'assets/animations/button_press.clip'
    clip.write_text(clip.read_text().replace('RightIndexProximal RightHand', 'RightIndexProximal LeftHand'))
    assert 'requires parent LeftHand' in run(*make, '--release', reject=True)
    assert 'warning:' in run(*make)
    assert not (app/'bundled/quick_tap/assets/animations/button_press.clip').exists()
    assert 'Finished quick_tap' in run(exe, '--test')
    clip.unlink()
    assert 'missing or incompatible' in run(*make, '--release', reject=True)
    shutil.rmtree(tap)
    shutil.copytree(root/'games/dawnstone_keep', games/'dawnstone_keep')
    run(*make, '--release')
    assert 'quick_tap' not in run(exe, '--catalog') and not (app/'bundled/quick_tap').exists()
    run(exe, '--profile', LICORNUS_PROFILE=profile)
    assert 'Finished dawnstone_keep' in run(exe, '--test', LICORNUS_PROFILE=profile)
    print('PASS  Invalid and deleted clips, strict release, tolerant development, Dawnstone alone', flush=True)
    # Add an independent game using only its own folder, then compile it with only the exported SDK.
    other = games/'sample_game'
    shutil.copytree(games/'dawnstone_keep', other)
    data = json.loads((games/'dawnstone_keep/game.json').read_text())
    data.update(id=other.name, title='Example')
    (other/'game.json').write_text(json.dumps(data))
    (other/'game.c').write_text((games/'dawnstone_keep/game.c').read_text().replace('dawnstone_keep', other.name))
    run(*make, '--release')
    assert 'sample_game available' in run(exe, '--catalog')
    run(sys.executable, 'product/sdk/package.py', other, '--out', 'standalone')
    shutil.rmtree(other)
    run(*make, '--release')
    assert 'sample_game' not in run(exe, '--catalog')
    (work/'standalone/sample_game').rename(app/'installed/sample_game')
    assert 'Finished sample_game' in run(exe, '--test', LC_ONLY='sample_game')
    print('PASS  Folder-only addition, removal, standalone compilation and native installation')
    assert export.read_bytes() == b'unpublished model'
    release = work/'product-release'
    app.parent.rename(release)
    run(sys.executable, 'tools/archives.py', release)
    with zipfile.ZipFile(release/'archives'/('licornus-'+(release/'.licornus-build').read_text()+'.zip')) as z:
        assert 'app/licornus'+suffix in z.namelist()
        assert not any(p.startswith(('app/exports/', 'app/installed/sample_game/')) for p in z.namelist())
    print('PASS  Local Studio exports survive rebuilding and stay out of packaged apps')
