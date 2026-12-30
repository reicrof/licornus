"""Check packaging and run the guide's example from an extracted native SDK."""
import json
import os
from pathlib import Path
import re
import struct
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
        bundled = [json.loads(p.read_text()) for p in (root/'games').glob('*/game.json')]
        bundled = [m for m in bundled if m['distribution'] in ('bundled', 'studio')]
        count = sum(m.get('role', m['distribution']) != 'studio' for m in bundled)
        assert {p.name for p in (tmp/'app/bundled').iterdir()} == {m['id'] for m in bundled}
        assert not list((tmp/'app/installed').iterdir())
        assert len(list(tmp.rglob('humanoid.glb'))) == 1
        model = (tmp/'app/assets/characters/humanoid.glb').read_bytes()
        doc = json.loads(model[20:20+struct.unpack_from('<I', model, 12)[0]])
        assert [a['name'] for a in doc['animations']] == sorted(p.stem for p in (root/'assets/animations').glob('*.clip'))
        assert not list((tmp/'app/assets').rglob('*.clip'))
        assert (tmp/'app/bundled/quick_tap/assets/animations/button_press.clip').is_file()
        assert len(list(tmp.rglob('ride.clip'))) == 1
        assert (tmp/'app/assets/ui/names/names.fwn').stat().st_size > 0
        wardrobe = tmp/'app/assets/characters'
        assert (wardrobe/'decals.cfg').read_text().startswith('licornus-decals 1')
        assert (wardrobe/'logos.png').is_file() and not (wardrobe/'logos.rgba').exists()
        for name in ['part.frag', 'pbr_part.frag', 'probe_part.frag']:
            assert (tmp/'app/shaders'/(name+'.spv')).is_file()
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
        assert f'Catalog: {count} games' in run(exe, '--catalog')
        neon.rename(tmp/'app/installed/neon_rash')
        assert 'Finished neon_rash' in run(exe, '--test', LC_ONLY='neon_rash')
        guide = (tmp/'sdk/authoring.md').read_text(encoding='utf-8')
        for title,name in [('## Start with one directory','first_press'),
                           ('### Shared character controller','fps_sample')]:
            example = guide.split(title, 1)[1].split('\n##', 1)[0]
            folder = tmp/name
            folder.mkdir()
            for lang, text in re.findall(r'```(json|c)\n(.*?)```', example, re.S):
                (folder/('game.'+lang)).write_text(text)
            run(sys.executable, 'sdk/package.py', folder, '--out', 'app/installed')
        assert 'Finished first_press' in run(exe, '--test', LC_ONLY='first_press')
        assert 'Loaded game fps_sample' in run(exe, '--conformance')
        print('PASS  Extracted app, package, compiled and ran both guide examples', platform)
