"""Offscreen integration measurements. Use the Linux release and a private temporary app."""
import argparse
import json
import os
from pathlib import Path
import shutil
import statistics
import sys
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--build', type=Path, default=root/'build/linux-x64-release')
parser.add_argument('--populate', action='store_true', help='Fill 400 entries with distinct Quick Tap fixtures and copy their assets')
parser.add_argument('--art', type=int, default=0, help='Extra prop libraries to scan, independent of native module count')
args = parser.parse_args()
build = args.build.resolve()


def populate(installed, count):
    template = root/'games/quick_tap'
    sys.path.insert(0, str(build/'sdk'))
    from package import compile_game, read_manifest
    source = (template/'game.c').read_text()
    metadata = read_manifest(template, build/'sdk/check')
    compiler = ['cc','-std=c11','-I',build/'sdk/include','-I',template]
    for i in range(count):
        name = f'probe_{i}'
        folder = installed/name
        folder.mkdir()
        shutil.copytree(build/'app/bundled/quick_tap/assets', folder/'assets')
        entry = folder/'game.c'
        entry.write_text(source.replace('"quick_tap"', f'"{name}"'))
        compile_game(folder,dict(metadata,id=name,title=f'Fixture {i}'),folder,False,compiler)
        entry.unlink()


with tempfile.TemporaryDirectory() as tmp:
    app = Path(tmp)/'app'
    shutil.copytree(build/'app', app, ignore=shutil.ignore_patterns('installed', 'exports'))
    installed = app/'installed'
    shutil.copytree(build/'packages/neon_rash', installed/'neon_rash')
    env = {k: v for k, v in os.environ.items() if not k.startswith(('LC_', 'LICORNUS_'))}
    env.update(FW_TEST_OFFSCREEN='1', SDL_AUDIO_DRIVER='dummy', LICORNUS_EXPORT_DIR=str(app/'exports'))

    def run(mode, **extra):
        result = subprocess.run(['/usr/bin/time', '-f', 'peak_kib %M', app/'licornus', mode],
                                env=dict(env, **extra), text=True, capture_output=True, timeout=180)
        if result.returncode:
            raise RuntimeError(result.stderr + result.stdout)
        print(mode, result.stderr.strip().splitlines()[-1])
        return result.stdout

    party = run('--party', LC_MODE='0', LC_BOTS='11')
    print(party.strip().splitlines()[-1])
    if args.populate:
        count = 400 - int(run('--catalog').split('Catalog: ')[1].split()[0])
        assert count > 0
        populate(installed, count)
        assert 'Selected 400 unique' in run('--scale')
        assert f'Finished probe_{count-1}' in run('--test', LC_ONLY=f'probe_{count-1}')
    if args.art:
        # The Studio browser scans loose art without activating the native modules.
        libraries = sorted([*(app/'bundled').glob('*/assets/*.glb'), *(installed/'neon_rash/assets').glob('*.glb')])
        for i in range(args.art):
            src = libraries[i % len(libraries)]
            dest = installed/f'art_{i}'/'assets'
            dest.mkdir(parents=True)
            for f in src.parent.glob(src.name+'*'):
                shutil.copy2(f,dest/f.name)
            meta = json.loads((installed/'neon_rash/game.json').read_text())
            meta.update(id=dest.parent.name,requires=dict(licornusApi=7,features=[],assets=['props.'+src.stem]))
            (dest.parent/'game.json').write_text(json.dumps(meta))
            (dest.parent/'game.so').write_bytes(b'catalog only')
        for _ in range(2):
            print(next(line for line in run('--smoke',LC_MEASURE='neon_rash').splitlines() if line.startswith('studio ')))
        raise SystemExit
    rows = [row.split() for row in run('--smoke', LC_MEASURE='neon_rash').splitlines()]
    for row in rows:
        if row[0] in ('catalog', 'outfit', 'studio', 'prepare') or (row[0] == 'present' and row[1] in ('1','2','11','32')):
            print(*row, 'ms')
    props = [row for row in rows if row[0] == 'props']
    assert props and any(int(row[2]) < int(row[1]) for row in props)
    print('instances / batches', sorted(set((int(row[1]), int(row[2])) for row in props)))
    print('median prop submission', statistics.median(float(row[3]) for row in props), 'us')
    print('median practice frame', statistics.median(float(row[2]) for row in rows
          if row[0] == 'present' and 12 <= int(row[1]) <= 52 and row[1] != '32'), 'ms')
