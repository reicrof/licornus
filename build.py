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

from tools.snapshots import codec, prepare_game
from tools.package import assets, compile_game, copy_assets, read_manifest, validate, pack_images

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
    run(*compiler, '-I'+str(sdk/'include'), 'src/animation.c', 'src/model_export.c', 'src/manifest.c', 'src/face.c', 'src/palette.c', 'src/decals.c', 'tools/check.c',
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
    clips = []
    for clip in sorted(set((shared/'animations').glob('*.clip')) | {idle}):
        if validate('licornus', clip, check, rig, required=(clip == idle), strict=strict):
            clips.append(clip)
        else:
            (app/clip).unlink(missing_ok=True)
    # Always start with the canonical source. Neither Studio exports nor the
    # previous build participate, so renaming or deleting a clip is sufficient.
    if clips:
        with tempfile.TemporaryDirectory(dir=app.parent) as folder:
            run(check, rig.as_posix(), '--bake', Path(folder).as_posix(),
                *(clip.as_posix() for clip in clips))
            (Path(folder)/rig.name).replace(app/rig)
        if strict:
            for clip in clips:
                (app/clip).unlink()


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
        pack_images(folder, dest, m, check)
        if dynamic:
            compile_game(folder, m, dest, windows, compiler, args.sdk/'tools')
            continue
        symbol = 'lc_entry_' + key
        obj = tmp/(key+'.o')
        wire_symbol = symbol + '_snapshot'
        wrapper = prepare_game(folder, tmp/('snapshot-'+key), compiler, args.sdk/'tools', wire_symbol)
        run(*compiler, '-DLC_ENTRY='+symbol, '-c', wrapper, '-o', obj)
        objects.append(obj)
        declarations.append(f'extern const LcGame *{symbol}(const LcHost*);')
        declarations.append(f'extern size_t {wire_symbol}(const void*, bool (*)(void*, const void*, size_t), void*);')
        entries.append('{"'+key+'",'+symbol+','+str(is_studio).lower()+','+wire_symbol+'},')
        (dest/'game.json').write_text(json.dumps(m, ensure_ascii=False, indent=2), encoding='utf-8')
    rows = declarations + ['static const Built built[]={'] + entries + ['{NULL,NULL,false,NULL}};']
    (tmp/'catalog.inc').write_text('\n'.join(rows))
    return objects


def publish_app(staged, dest, preserve=('installed', 'exports')):
    """Keep the working directory of running apps valid across rebuilds."""
    if dest.is_symlink():
        sys.exit(f'Refusing to publish through a symlink: {dest}')
    if not dest.exists():
        staged.rename(dest)
        return
    # The app opens clips and other assets on demand. Replace complete files
    # on the same filesystem and prune only entries absent from the new build.
    for old in dest.iterdir():
        if old.name in preserve:
            continue
        new = staged/old.name
        if old.is_symlink():
            old.unlink()
        elif old.is_dir():
            if not new.is_dir():
                shutil.rmtree(old)
        elif not new.is_file():
            old.unlink()
    for item in staged.iterdir():
        target = dest/item.name
        if item.name in preserve and (target.exists() or target.is_symlink()):
            continue
        if item.is_dir() and target.is_dir():
            publish_app(item, target, ())
        else:
            item.replace(target)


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
    recovery_header = args.sdk/'include/fieldwork/recovery.h'
    if not recovery_header.is_file() or 'fw_recovery_align' not in recovery_header.read_text():
        sys.exit('Rebuild the integrated Fieldwork SDK with evaluated-pose matching for character recovery (see README).')
    windows = args.windows or NATIVE_WINDOWS
    cross = windows and not NATIVE_WINDOWS
    if 'fw_ragdoll_pose_shapes' not in (args.sdk/'include/fieldwork/ragdoll.h').read_text():
        sys.exit('Rebuild the integrated Fieldwork SDK: missing posed collider queries')
    if 'void fw_audio_pause(' not in (args.sdk/'include/fieldwork/audio.h').read_text():
        sys.exit('Rebuild the integrated Fieldwork SDK: missing synchronized audio transport and asynchronous decode')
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
        shader_compiler = host/'tools'/('fieldwork-shader.exe' if NATIVE_WINDOWS else 'fieldwork-shader')
        (app/'shaders').mkdir(exist_ok=True)
        run(shader_compiler, 'shaders/practice.frag', app/'shaders/practice.frag.spv')
        if (args.sdk/'licenses').exists():
            shutil.copytree(args.sdk/'licenses', app/'licenses')
        (app/'installed').mkdir()
        shutil.copytree('include', sdk/'include')
        shutil.copy2('tools/package.py', sdk)
        shutil.copy2('tools/snapshots.py', sdk)
        for tool in ['snapshot_codegen.py', 'world_codegen.py', 'zig/world_generate.zig', 'zig/reflect_common.zig']:
            output = sdk/'snapshot_tools'/tool
            output.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(args.sdk/'tools'/tool, output)
        if cross:
            compile_checker(compiler, args.sdk, True, sdk/'check.exe')
        else:
            shutil.copy2(check, sdk/check.name)
        if Path('docs/authoring.md').is_file():
            shutil.copy2('docs/authoring.md', sdk)
        if Path('docs/assets.md').is_file():
            shutil.copy2('docs/assets.md', app/'ASSETS.md')
        codec('src/network_state.h', 'LcNetworkState', tmp/'host-snapshot',
              [*compiler, '-I'+str(args.sdk/'include')], args.sdk/'tools')
        objects = games(tmp, args, compiler, check, windows)
        run(*compiler, '-I'+str(args.sdk/'include'), '-I'+str(tmp), '-I'+str(tmp/'host-snapshot'), *sorted(Path('src').glob('*.c')),
            *objects, *libs(args.sdk, windows), '-o', app/exe)
        if args.release:
            for debug in tmp.rglob('*.pdb'):
                debug.unlink()
        publish_app(app, out/'app')
        for name in ['sdk', 'packages']:
            dest = out/name
            if dest.exists():
                shutil.rmtree(dest)
            (tmp/name).rename(dest)
    print(out/'app'/exe)


if __name__ == '__main__':
    main()
