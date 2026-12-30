#!/usr/bin/env python3
"""Build Licornus with an exported Fieldwork SDK and Zig's native or cross C toolchain."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from tools.package import assets, compile_game, copy_assets, read_manifest, validate

ROOT = Path(__file__).resolve().parent
NATIVE_WINDOWS = sys.platform == 'win32'
LOCAL_SDK = ROOT/'build'/('fw-integrated-windows' if NATIVE_WINDOWS else 'fw-integrated-linux')/'engine'
DEFAULT_SDK = Path(os.environ.get('FIELDWORK_SDK', LOCAL_SDK))
COMMON = ['zig', 'cc', '-std=c11', '-Iinclude', '-Wall', '-Wextra', '-Wno-nullability-completeness']


def run(*cmd):
    subprocess.run(cmd, check=True)


def libs(sdk, windows):
    archives = sorted((sdk/'lib').glob('*.lib' if windows else '*.a'))
    if not archives:
        sys.exit(f'Missing Fieldwork SDK in {sdk}')
    system = ('ws2_32 ole32 version imm32 gdi32 winmm setupapi shell32 oleaut32 uuid '
              'advapi32 user32 cfgmgr32' if windows else 'dl m pthread')
    return archives + ['-lc++'] + ['-l' + name for name in system.split()]


def compile_checker(compiler, sdk, windows, destination):
    run(*compiler, '-I'+str(sdk/'include'), 'src/animation.c', 'src/manifest.c', 'src/face.c', 'src/palette.c', 'src/decals.c', 'tools/check.c',
        *libs(sdk, windows), '-o', destination)


def shared_assets(app, check, strict):
    shared = Path('assets')
    rig = shared/'characters/humanoid.glb'
    shutil.copytree(shared, app/'assets', dirs_exist_ok=True)
    for name in ['body0_0.part', 'body0_1.part', 'head0.part', 'head1.part', 'humanoid.glb', 'logos.png', 'decals.cfg']:
        validate('licornus', rig.parent/name, check, rig, strict=strict)
    faces = rig.parent/'faces'
    for path in sorted(set(faces.glob('*.png')) | {faces/'normal.png', faces/'_stubble.png'}):
        if not validate('licornus', path, check, rig, strict=strict):
            (app/path).unlink(missing_ok=True)
    idle = shared/'animations/idle.clip'
    for clip in sorted(set((shared/'animations').glob('*.clip')) | {idle}):
        if not validate('licornus', clip, check, rig, required=(clip == idle), strict=strict):
            (app/clip).unlink(missing_ok=True)


def games(tmp, args, compiler, check, windows):
    objects, declarations, entries = [], [], []
    ids = set()
    studio = None
    for manifest in sorted(Path('games').glob('*/game.json')):
        folder = manifest.parent
        m = read_manifest(folder, check)
        key = m['id']
        if key in ids:
            sys.exit(f'Duplicate game {key}')
        ids.add(key)
        dynamic = m['distribution'] == 'package' or key in args.external
        is_studio = not dynamic and m.get('role') == 'studio'
        if is_studio:
            if studio is not None:
                sys.exit(f'Only one Model Studio game can be bundled: {studio}, {key}')
            studio = key
        dest = tmp / ('packages' if dynamic else 'app/bundled') / key
        dest.mkdir(parents=True)
        copy_assets(folder, dest, assets(folder, m, Path('assets'), check, args.release))
        if dynamic:
            compile_game(folder, m, dest, windows, compiler)
            continue
        symbol = 'lc_entry_' + key
        obj = tmp/(key+'.o')
        run(*compiler, '-DLC_ENTRY='+symbol, '-c', folder/'game.c', '-o', obj)
        objects.append(obj)
        declarations.append(f'extern const LcGame *{symbol}(const LcHost*);')
        entries.append('{"'+key+'",'+symbol+','+str(is_studio).lower()+'},')
        (dest/'game.json').write_text(json.dumps(m, ensure_ascii=False, indent=2), encoding='utf-8')
    rows = declarations + ['static const Built built[]={'] + entries + ['{NULL,NULL,false}};']
    (tmp/'catalog.inc').write_text('\n'.join(rows))
    return objects


def main():
    os.chdir(ROOT)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk', type=Path)
    parser.add_argument('--host-sdk', type=Path, help='Native SDK for cross-build validation')
    parser.add_argument('--release', action='store_true')
    parser.add_argument('--windows', action='store_true')
    parser.add_argument('--external', action='append', default=[], help='Package a bundled game separately')
    parser.add_argument('--out', type=Path)
    args = parser.parse_args()
    if args.sdk is None:
        if args.windows and not NATIVE_WINDOWS:
            args.sdk = Path(os.environ.get('FIELDWORK_WINDOWS_SDK', ROOT/'build/fw-integrated-windows/engine'))
        else:
            args.sdk = DEFAULT_SDK
    if not (args.sdk/'include/fieldwork/overlays.h').is_file():
        sys.exit('Use the integrated Fieldwork SDK with overlays and Unicode text (see README).')
    windows = args.windows or NATIVE_WINDOWS
    cross = windows and not NATIVE_WINDOWS
    host = args.host_sdk or (DEFAULT_SDK if cross else args.sdk)
    platform = 'windows-x64' if windows else 'linux-x64'
    exe = 'licornus.exe' if windows else 'licornus'
    out = args.out or Path('build')/(platform+('-release' if args.release else ''))
    out.mkdir(parents=True, exist_ok=True)
    marker = out/'.licornus-build'
    if not marker.exists():
        if any((out/name).exists() for name in ['app', 'packages', 'sdk', 'check', 'check.exe']):
            sys.exit(f'{out} is not a Licornus output. Choose an empty --out folder.')
        marker.write_text(platform)
    if marker.read_text() != platform:
        sys.exit('Choose a different output directory for each platform')

    check = out/('check.exe' if NATIVE_WINDOWS else 'check')
    compile_checker(COMMON, host, NATIVE_WINDOWS, check)
    compiler = COMMON + (['-target', 'x86_64-windows-gnu'] if cross else [])
    compiler += ['-O2', '-DLC_RELEASE'] if args.release else ['-g']

    # Only replace the generated directories after validation and linking succeed.
    with tempfile.TemporaryDirectory(dir=out) as name:
        tmp = Path(name)
        app, sdk = tmp/'app', tmp/'sdk'
        (tmp/'packages').mkdir()
        shutil.copytree(args.sdk/'bin', app)
        shared_assets(app, check, args.release)
        if (args.sdk/'licenses').exists():
            shutil.copytree(args.sdk/'licenses', app/'licenses')
        (app/'installed').mkdir()
        shutil.copytree('include', sdk/'include')
        shutil.copy2('tools/package.py', sdk)
        if cross:
            compile_checker(compiler, args.sdk, True, sdk/'check.exe')
        else:
            shutil.copy2(check, sdk/check.name)
        if Path('docs/authoring.md').is_file():
            shutil.copy2('docs/authoring.md', sdk)
        if Path('docs/assets.md').is_file():
            shutil.copy2('docs/assets.md', app/'ASSETS.md')
        objects = games(tmp, args, compiler, check, windows)
        run(*compiler, '-I'+str(args.sdk/'include'), '-I'+str(tmp), *sorted(Path('src').glob('*.c')),
            *objects, *libs(args.sdk, windows), '-o', app/exe)
        if args.release:
            for debug in tmp.rglob('*.pdb'):
                debug.unlink()
        for name in ['app', 'sdk', 'packages']:
            dest = out/name
            if dest.exists():
                if name == 'app':
                    for folder in ('installed', 'exports'):
                        if (dest/folder).is_dir():
                            shutil.copytree(dest/folder, app/folder, dirs_exist_ok=True, symlinks=True)
                shutil.rmtree(dest)
            (tmp/name).rename(dest)
    print(out/'app'/exe)


if __name__ == '__main__':
    main()
