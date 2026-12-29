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
parser.add_argument('--sdk', type=Path, default=root.parent/'Fieldwork/zig-out/engine')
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
    for name in ['include', 'tools', 'src', 'assets']:
        shutil.copytree(root/name, work/name)
    shutil.copy2(root/'build.py', work)
    games = work/'games'
    games.mkdir()
    make = [sys.executable, 'build.py', '--sdk', sdk, '--host-sdk', sdk, '--out', 'product']
    app = work/'product/app'
    exe = app/('licornus'+suffix)
    tap = games/'quick_tap'
    shutil.copytree(root/'games/quick_tap', tap)
    run(*make, '--release')
    assert 'Catalog: 1 games' in run(exe, '--catalog')
    profile = str(work/'player')
    run(exe, '--profile', LICORNUS_PROFILE=profile, LC_WRITE_PROFILE='1')
    baseline = run(exe, '--test', LICORNUS_PROFILE=profile)
    # Standalone apps can store work in progress beside the executable.
    export = app/'exports/humanoid.glb'
    export.parent.mkdir()
    export.write_bytes(b'unpublished model')
    run(*make, '--release', '--external', 'quick_tap')
    assert export.read_bytes() == b'unpublished model'
    assert 'Catalog: 0 games' in run(exe, '--catalog')
    package = work/'product/packages/quick_tap'
    run(exe, '--refresh', LC_TEST_ID='quick_tap', LC_TEST_PACKAGE=str(package))
    package.rename(app/'installed/quick_tap')
    assert run(exe, '--test', LICORNUS_PROFILE=profile) == baseline
    (app/'installed/quick_tap').rename(package)
    print('PASS  Identical Quick Tap result as the only bundled and only installed game', flush=True)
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
    other.mkdir()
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
