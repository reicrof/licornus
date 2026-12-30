"""Public SDK fixtures for flight bindings, Enter, calibration and intro overlap."""
import argparse
import json
import os
import platform as runtime_platform
from pathlib import Path
import shutil
import subprocess
import sys
import struct
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[1]
EXT = '.exe' if sys.platform == 'win32' else ''


def surface_packages(app, build, run):
    """Compile the same public physics fixture with each declared mouse policy."""
    names = ['practice_physics', 'presentation_surface', 'surface_invalid', 'surface_off', 'surface_free']
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        for name in names:
            template = 'presentation_surface' if name == 'presentation_surface' else 'practice_physics'
            dest = folder/name
            shutil.copytree(ROOT/'tests/fixtures'/template, dest)
            if name.startswith('surface_'):
                manifest = json.loads((dest/'game.json').read_text())
                manifest['id'] = name
                manifest['input']['look'] = {'surface_invalid': 'drag', 'surface_off': 'off',
                                            'surface_free': 'free'}[name]
                (dest/'game.json').write_text(json.dumps(manifest))
                source = (dest/'game.c').read_text().replace('"practice_physics"', json.dumps(name))
                (dest/'game.c').write_text('#define TEST_MOUSE 1\n' + source)
            if name == 'presentation_surface':
                # A square source makes a half-clipped image's UV range unambiguous.
                def chunk(kind, data):
                    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind+data))
                pixels = b''.join(b'\0' + bytes([255, y*4, 64, 255])*64 for y in range(64))
                png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 64, 64, 8, 6, 0, 0, 0))
                png += chunk(b'IDAT', zlib.compress(pixels)) + chunk(b'IEND', b'')
                (dest/'assets/images').mkdir(parents=True)
                (dest/'assets/images/test.png').write_bytes(png)
            run(sys.executable, build/'sdk/package.py', dest, '--app', app, '--out', app/'installed')
    return names


def check(app, build, run, render=False, capture=None):
    exe = app / ('licornus' + EXT)
    installed = app / 'installed'
    for name in ('preparation_fixture', 'practice_cycle', 'ready_only', 'presentation_ownership'):
        run(sys.executable, build/'sdk/package.py', ROOT/'tests/fixtures'/name,
            '--app', app, '--out', installed)
    fixture = installed/'preparation_fixture'
    assert (fixture/'assets/tutorial.png').is_file()
    assert not (fixture/'assets/images/optional.png').exists()
    assert 'Preparation lifecycle' in run(exe, '--test', LC_PREGAME_TEST='1')
    profile = app.parent/'pregame.sav'
    output = run(exe, '--test', LC_PREGAME_CASES='1', LICORNUS_PROFILE=str(profile))
    assert 'PASS One Plane' in output, output
    assert 'preferences reloaded' in run(exe, '--test', LC_PREGAME_CASES='1', LC_PREF_CHECK='1',
                                        LICORNUS_PROFILE=str(profile))
    output = run(exe, '--test', LC_INPUT_CASES='1', LICORNUS_PROFILE=str(app.parent/'input.sav'))
    assert 'PASS shared input' in output, output
    surfaces = surface_packages(app, build, run)
    output = run(exe, '--test', LC_SURFACE_CASES='1', LICORNUS_PROFILE=str(app.parent/'surface.sav'))
    assert 'PASS surface contracts' in output, output
    assert 'PASS short required briefing' in output, output
    output = run(exe, '--test', LC_OWNERSHIP_CASES='1',
                 LICORNUS_PROFILE=str(app.parent/'ownership.sav'))
    assert 'PASS presentation physics' in output, output
    # Fail only the native fixture's distinctive allocations. Production code
    # has no fault-injection flags or substitute allocator.
    if sys.platform == 'linux' and runtime_platform.libc_ver()[0] == 'glibc':
        shim = app.parent/'fail-allocation.so'
        run('zig', 'cc', '-shared', '-fPIC', ROOT/'tests/fail_allocation.c', '-o', shim)
        for kind, size, calls in [('practice', '65537', '1,2,4,6'), ('presentation', '65539', '1')]:
            output = run(exe, '--test', LC_OWNERSHIP_CASES='1', LC_ALLOCATION_CASES=kind,
                         LC_TEST_ALLOC_SIZE=size, LC_TEST_ALLOC_AT=calls, LD_PRELOAD=str(shim),
                         LICORNUS_PROFILE=str(app.parent/f'allocation-{kind}.sav'))
            assert 'PASS allocation failure, retry and ownership' in output, output
    if render:
        extra = {'LC_CAPTURE_DIR': str(capture)} if capture else {}
        if capture:
            Path(capture).mkdir(parents=True, exist_ok=True)
        output = run(exe, '--smoke', LC_PREGAME_CASES='1',
                     LICORNUS_PROFILE=str(app.parent/'pregame-render.sav'), **extra)
        assert 'PASS One Plane' in output, output
        for theme in ('base', 'midas'):
            extra = {'LC_TEST_MIDAS': '1'} if theme == 'midas' else {}
            if capture:
                directory = Path(capture)/theme
                directory.mkdir(exist_ok=True)
                extra['LC_CAPTURE_DIR'] = str(directory)
            output = run(exe, '--smoke', LC_INPUT_CASES='1',
                         LICORNUS_PROFILE=str(app.parent/f'input-{theme}.sav'), **extra)
            assert 'PASS shared input' in output and output.count('PASS rendered') == 4, output
            output = run(exe, '--smoke', LC_SURFACE_CASES='1',
                         LICORNUS_PROFILE=str(app.parent/f'surface-{theme}.sav'), **extra)
            assert 'PASS surface contracts' in output and output.count('PASS rendered surface') == 10, output
            output = run(exe, '--smoke', LC_OWNERSHIP_CASES='1',
                         LICORNUS_PROFILE=str(app.parent/f'ownership-{theme}.sav'), **extra)
            assert 'PASS presentation physics' in output and output.count('PASS rendered ownership') == 3, output
    for name in ('preparation_fixture', 'practice_cycle', 'ready_only', 'presentation_ownership', *surfaces):
        shutil.rmtree(installed/name)
    print('PASS GameJam preparation cases, preference persistence, isolated RNG and surface geometry', flush=True)
    print('PASS presentation physics, independent casts, allocation failures and UI/input ownership', flush=True)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    platform = 'windows-x64' if EXT else 'linux-x64'
    cli.add_argument('build', type=Path, nargs='?', default=ROOT/'build'/(platform+'-release'))
    cli.add_argument('--render', action='store_true')
    cli.add_argument('--capture', type=Path)
    args = cli.parse_args()
    env = {k: v for k, v in os.environ.items() if not k.startswith(('LC_', 'LICORNUS_'))}
    env.update(FW_TEST_OFFSCREEN='1', SDL_AUDIO_DRIVER='dummy')

    def run(*cmd, **extra):
        result = subprocess.run(cmd, env=dict(env, **extra), text=True, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=180)
        assert result.returncode == 0, result.stdout
        return result.stdout

    with tempfile.TemporaryDirectory() as folder:
        app = Path(folder)/'app'
        shutil.copytree(args.build/'app', app, ignore=shutil.ignore_patterns('installed', 'exports'))
        (app/'installed').mkdir()
        check(app, args.build.resolve(), run, args.render, args.capture)
