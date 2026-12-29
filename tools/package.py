"""Compile a trusted minigame using only the public headers and Zig."""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

FEATURES = {'humanoid.hands', 'race_movement', 'trails'}


def read_manifest(folder):
    manifest = folder / 'game.json'
    m = json.loads(manifest.read_text(encoding='utf-8'))
    key = m['id']
    if key != folder.name or not re.fullmatch('[a-z][a-z0-9_]{0,42}', key):
        raise ValueError(f'{manifest}: invalid id {key}')
    if m['distribution'] not in ('bundled', 'package'):
        raise ValueError(f'{key}: expected bundled or package')
    for field, limit in [('title', 64), ('version', 32), ('instructions', 220), ('controls', 160)]:
        if not isinstance(m[field], str) or not 0 < len(m[field].encode()) < limit:
            raise ValueError(f'{key}: invalid {field}')
    if not 2 <= m['min'] <= m['max'] <= 12:
        raise ValueError(f'{key}: invalid player limits')
    req = m['requires']
    ids = req['assets'] + m.get('optionalAssets', [])
    clips = []
    for asset in ids:
        if not re.fullmatch(r'(?:(?:characters|animations|local|props|sharedProps|sound)\.[a-zA-Z0-9_]{1,31}|faces\.[a-z][a-z0-9_-]{0,30})', asset):
            raise ValueError(f'{key}: invalid asset {asset}')
        if asset.startswith(('animations.', 'local.')):
            clips.append(asset.split('.')[1])
    if len(set(clips)) != len(clips) or len(clips) > 48 or len(set(ids)) != len(ids):
        raise ValueError(f'{key}: duplicate asset, ambiguous clip or too many clips')
    if sum(asset.startswith('sound.') for asset in ids) > 12:
        raise ValueError(f'{key}: too many sound effects')
    if sum(asset.startswith(('props.', 'sharedProps.')) for asset in ids) > 8:
        raise ValueError(f'{key}: SDK 1 accepts up to eight prop libraries')
    if sum(asset.startswith('faces.') for asset in ids) > 29:
        raise ValueError(f'{key}: too many face expressions')
    for file in folder.rglob('*.[ch]'):
        for name in re.findall(r'#\s*include\s*[<"]([^">]+)', file.read_text(encoding='utf8')):
            if '..' in name or name.startswith(('/', 'fieldwork/', 'SDL3/', 'games/', 'src/')):
                raise ValueError(f'{file}: forbidden include {name}')
    return m


def validate(owner, path, check, rig, required=True, strict=True):
    if not path.is_file() or not path.stat().st_size:
        ok = False
    elif path.suffix == '.png':
        ok = not subprocess.run([check, path, '--face', owner]).returncode
    elif path.suffix == '.clip':
        ok = not subprocess.run([check, rig, owner, path]).returncode
    elif path.suffix == '.glb' and path != rig:
        ok = not subprocess.run([check, path, '--props', owner]).returncode
    else:
        ok = True
    if not ok:
        msg = f'{owner}: missing or incompatible asset {path}'
        if required and strict:
            sys.exit(msg)
        else:
            print('warning:', msg, file=sys.stderr)
    return ok



def assets(folder, m, shared, check, strict=True):
    """Resolve inputs once, even when building away from the host repository."""
    req = m['requires']
    for item in req['assets'] + m.get('optionalAssets', []):
        typ, name = item.split('.')
        path = {
            'faces': shared / 'characters/faces' / (name + '.png'),
            'characters': shared / 'characters' / (name + '.glb'),
            'animations': shared / 'animations' / (name + '.clip'),
            'local': folder / 'assets/animations' / (name + '.clip'),
            'props': folder / 'assets' / (name + '.glb'),
            'sharedProps': shared / (name + '.glb'),
            'sound': folder / 'assets/audio' / (name + '.wav')
        }[typ]
        if typ == 'sound' and not path.is_file():
            path = shared / 'audio' / (name + '.wav')
        if validate(m['id'] + ' / ' + item, path, check, shared/'characters/humanoid.glb',
                    item in req['assets'], strict):
            yield path
    for extra in ['cover.r8', 'audio/music.ogg', 'audio/action.wav']:
        path = folder/'assets'/extra
        if path.is_file():
            yield path


def copy_assets(folder, dest, files):
    for path in files:
        if folder in path.parents:
            target = dest / path.relative_to(folder)
            target.parent.mkdir(exist_ok=True, parents=True)
            shutil.copy2(path, target)


def compile_game(folder, metadata, dest, windows, compiler):
    platform = 'windows-x64' if windows else 'linux-x64'
    lib = 'game.dll' if windows else 'game.so'
    flags = [] if windows else ['-fPIC', '-Wl,--no-undefined', '-lm']
    subprocess.run([*compiler, '-DLC_PACKAGE', '-shared', *flags, folder / 'game.c',
                    '-o', dest / lib], check=True)
    if windows:
        for name in ['game.pdb', 'game.lib']:
            (dest/name).unlink(missing_ok=True)
    (dest / 'game.json').write_text(json.dumps(dict(metadata, platform=platform), indent=2))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('folder', type=Path)
    p.add_argument('--out', type=Path, default=Path('packages'))
    p.add_argument('--windows', action='store_true')
    p.add_argument('--app', type=Path, help='Target app with the shared assets')
    args = p.parse_args()
    folder = args.folder.resolve()
    m = read_manifest(folder)
    req = m['requires']
    if m['manifestVersion'] != 1 or req['licornusApi'] != 1 or set(req['features']) - FEATURES:
        sys.exit('Incompatible with this SDK')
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
        check = sdk / ('check.exe' if sys.platform == 'win32' else 'check')
        if not check.is_file() or not (app / 'assets/characters/humanoid.glb').is_file():
            sys.exit('Use the exported sdk/package.py next to its matching app, or supply --app.')
        copy_assets(folder, stage, assets(folder, m, app / 'assets', check))
        compile_game(folder, m, stage, windows, compiler)
        stage.rename(dest)
    print(dest)


if __name__ == '__main__':
    main()
