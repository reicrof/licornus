"""Check packaging and run the guide's example from an extracted native SDK."""
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import zipfile

root = Path(__file__).resolve().parents[1]
win = sys.platform == 'win32'
native = 'windows-x64' if win else 'linux-x64'
env = dict(os.environ, FW_TEST_OFFSCREEN='1', SDL_AUDIO_DRIVER='dummy')


def run(*args, **extra):
    return subprocess.check_output(args, env=dict(env, **extra), cwd=tmp, text=True, timeout=120)


for platform in (sys.argv[1:] or [native]):
    archives = root/'build'/(platform+'-release')/'archives'
    with tempfile.TemporaryDirectory() as d:
        tmp = Path(d)
        for name in ['licornus', 'licornus-sdk', 'neon_rash']:
            with zipfile.ZipFile(archives/f'{name}-{platform}.zip') as z:
                assert z.testzip() is None
                if name == 'licornus':
                    assert not any('neon_rash' in p or '/ion.glb' in p for p in z.namelist())
                z.extractall(tmp)
        assert {p.name for p in (tmp/'app/bundled').iterdir()} == {'quick_tap', 'dawnstone_keep'}
        assert not list((tmp/'app/installed').iterdir())
        assert len(list(tmp.rglob('humanoid.glb'))) == 1
        neon = tmp/'neon_rash'
        meta = json.loads((neon/'game.json').read_text())
        assert meta['platform'] == platform and meta['id'] == 'neon_rash'
        assert (neon/('game.dll' if platform == 'windows-x64' else 'game.so')).is_file()
        if platform != native:
            print('PASS  Archive layout and platform', platform)
            continue
        exe = tmp/'app'/('licornus.exe' if win else 'licornus')
        checker = tmp/'sdk'/('check.exe' if win else 'check')
        exe.chmod(0o755)
        checker.chmod(0o755)
        assert 'Catalog: 2 games' in run(exe, '--catalog')
        neon.rename(tmp/'app/installed/neon_rash')
        assert 'Finished neon_rash' in run(exe, '--test', LC_ONLY='neon_rash')
        guide = (tmp/'sdk/authoring.md').read_text(encoding='utf-8')
        first = tmp/'first_press'
        first.mkdir()
        for lang, text in re.findall(r'```(json|c)\n(.*?)```', guide, re.S):
            (first/('game.'+lang)).write_text(text)
        run(sys.executable, 'sdk/package.py', first, '--out', 'app/installed')
        assert 'Finished first_press' in run(exe, '--test', LC_ONLY=first.name)
        print('PASS  Extracted app, package, compiled guide example and ran it', platform)
