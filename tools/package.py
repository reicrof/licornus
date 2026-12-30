"""Compile a trusted minigame using only the public headers and Zig."""
try:
    from .snapshots import prepare_game
except ImportError:
    from snapshots import prepare_game

import argparse
import json
from functools import cache
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile


@cache
def runtime_contract(check):
    return json.loads(subprocess.check_output([check, '--contract']))


def read_manifest(folder, check):
    manifest = folder / 'game.json'
    if subprocess.run([check, manifest, '--manifest', folder.name]).returncode:
        sys.exit(1)
    m = json.loads(manifest.read_text(encoding='utf-8'))
    m['requires'].update(runtime_contract(check))
    if m['distribution'] == 'studio':
        m.update(distribution='bundled', role='studio')
    for file in folder.rglob('*.[ch]'):
        for name in re.findall(r'#\s*include\s*[<"]([^">]+)', file.read_text(encoding='utf8')):
            if '..' in name or name.startswith(('/', 'fieldwork/', 'SDL3/', 'games/', 'src/')):
                raise ValueError(f'{file}: forbidden include {name}')
    return m


def validate(owner, path, check, rig, required=True, strict=True, index=None):
    if not path.is_file() or not path.stat().st_size:
        ok = False
    elif path.suffix == '.wav':
        ok = not subprocess.run([check, path, '--audio', owner]).returncode
    elif path.name == 'decals.cfg':
        ok = not subprocess.run([check, path, '--decals', owner]).returncode
    elif path.suffix == '.png':
        option = '--logos' if path.name == 'logos.png' and path.parent.name == 'characters' else '--face'
        if path.parent.name == 'effects' and path.name == 'blood.png':
            option = '--blood'
        if path.parent.name == 'images':
            option = '--image'
        ok = not subprocess.run([check, path, option, owner]).returncode
    elif path.suffix == '.clip':
        ok = not subprocess.run([check, rig, owner, path]).returncode
    elif path.suffix == '.glb' and path != rig:
        result = subprocess.run([check, path, '--parts', owner], stdout=subprocess.PIPE, text=True)
        ok = not result.returncode
        if ok and index is not None:
            index[path] = result.stdout
    else:
        ok = True
    if not ok:
        msg = f'{owner}: missing or incompatible asset {path}'
        if required and strict:
            sys.exit(msg)
        else:
            print('warning:', msg, file=sys.stderr)
    return ok


def assets(folder, m, shared, check, strict=True, baked=False):
    """Resolve inputs once, even when building away from the host repository."""
    index = {}
    animations = None
    resolved = subprocess.check_output([check, folder/'game.json', '--files', m['id'], folder], text=True)
    for line in resolved.splitlines():
        request, scope, filename = line.split('\t')
        path = (folder/'assets' if scope == 'L' else shared) / filename
        if baked and scope != 'L' and path.suffix == '.clip':
            if animations is None:
                animations = set(subprocess.check_output(
                    [check, shared/'characters/humanoid.glb', '--animations'], text=True).splitlines())
            if path.stem in animations:
                continue
            if request[0] == '+':
                sys.exit(f"{m['id']}: missing required animation {path.stem} in humanoid.glb")
            print(f"warning: {m['id']}: missing optional animation {path.stem}", file=sys.stderr)
            continue
        if validate(m['id'] + ' / ' + request[1:], path, check, shared/'characters/humanoid.glb',
                    request[0] == '+', strict, index):
            yield path, index.get(path)
    found = {line.split('\t')[0] for data in index.values() for line in data.splitlines()}
    for name in m['requires'].get('parts', []):
        if name not in found:
            message = f"{m['id']}: missing required prop part {name}"
            if strict:
                sys.exit(message)
            print('warning:', message, file=sys.stderr)
    for extra in ['cover.r8', 'audio/music.ogg', 'audio/action.wav', 'audio/CREDITS.md']:
        path = folder/'assets'/extra
        if path.is_file():
            yield path, None


def copy_assets(folder, dest, files):
    for path, index in files:
        if folder in path.parents:
            target = dest / path.relative_to(folder)
            target.parent.mkdir(exist_ok=True, parents=True)
            shutil.copy2(path, target)
            if index:
                header = f"lc-parts-1 {target.stat().st_size} {len(index.splitlines())}\n"
                target.with_suffix('.glb.parts').write_bytes((header + index).encode('utf-8'))


def pack_images(folder, dest, m, check):
    ids = m['requires'].get('assets', []) + m.get('optionalAssets', [])
    images = [dest/'assets/images'/f"{name[7:]}.png" for name in ids if name.startswith('images.')]
    if images:
        (dest/'assets').mkdir(parents=True, exist_ok=True)
        # Declaration order is the public atlas index; never sort or omit a slot.
        subprocess.run([check, dest/'assets/tutorial.png', '--images',
                        *[path if path.is_file() else '-' for path in images]], check=True)


def compile_game(folder, metadata, dest, windows, compiler, snapshot_tools=None):
    platform = 'windows-x64' if windows else 'linux-x64'
    lib = 'game.dll' if windows else 'game.so'
    flags = [] if windows else ['-fPIC', '-Wl,--no-undefined', '-lm']
    import tempfile
    tools = snapshot_tools or Path(__file__).resolve().parent/'snapshot_tools'
    with tempfile.TemporaryDirectory(prefix='licornus-snapshot-') as tmp:
        wrapper = prepare_game(folder, tmp, compiler, tools, 'licornus_network_snapshot')
        subprocess.run([*compiler, '-DLC_PACKAGE', '-shared', wrapper, *flags,
                        '-o', dest / lib], check=True)
    if windows:
        for name in ['game.pdb', 'game.lib']:
            (dest/name).unlink(missing_ok=True)
    manifest = dict(metadata, platform=platform, distribution='package')
    (dest / 'game.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding='utf-8')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('folder', type=Path)
    p.add_argument('--out', type=Path, default=Path('packages'))
    p.add_argument('--windows', action='store_true')
    p.add_argument('--app', type=Path, help='Target app with the shared assets')
    args = p.parse_args()
    folder = args.folder.resolve()
    check = Path(__file__).resolve().parent / ('check.exe' if sys.platform == 'win32' else 'check')
    if not check.is_file():
        sys.exit('Use the exported sdk/package.py next to its matching checker.')
    m = read_manifest(folder, check)
    includes = Path(__file__).resolve().parent / 'include'
    if not includes.exists():
        includes = includes.parent.parent / 'include'
    windows = args.windows or sys.platform == 'win32'
    compiler = ['zig', 'cc', '-O2', '-std=c11', '-I' + str(includes)]
    if args.windows:
        compiler += ['-target', 'x86_64-windows-gnu']
    args.out.mkdir(parents=True, exist_ok=True)
    dest = args.out / m['id']
    if dest.exists():
        sys.exit(f'{dest} already exists. Choose a fresh --out directory.')
    with tempfile.TemporaryDirectory(dir=args.out) as tmp:
        stage = Path(tmp) / m['id']
        stage.mkdir()
        sdk = includes.parent
        app = args.app or sdk.parent / 'app'
        if not check.is_file() or not (app / 'assets/characters/humanoid.glb').is_file():
            sys.exit('Use the exported sdk/package.py next to its matching app, or supply --app.')
        copy_assets(folder, stage, assets(folder, m, app / 'assets', check, baked=True))
        pack_images(folder, stage, m, check)
        compile_game(folder, m, stage, windows, compiler)
        stage.rename(dest)
    print(dest)


if __name__ == '__main__':
    main()
