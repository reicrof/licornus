"""Manifest-driven SDK tests. Run against a native release, independent of the reference lineup."""
import argparse
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
os.chdir(root)
sys.path.insert(0, str(root))
from tools.parts import unity_mesh

windows = sys.platform == 'win32'
ext = '.exe' if windows else ''
lib = 'game.dll' if windows else 'game.so'
native = 'windows-x64' if windows else 'linux-x64'
cli = argparse.ArgumentParser(description=__doc__)
cli.add_argument('build', type=Path, nargs='?', default=Path('build')/(native+'-release'))
cli.add_argument('--render', action='store_true')
args = cli.parse_args()
build = args.build.resolve()
env = {k:v for k,v in os.environ.items() if not k.startswith(('LC_', 'LICORNUS_'))}
env.update(FW_TEST_OFFSCREEN='1', SDL_AUDIO_DRIVER='dummy')


def run(*command, reject=False, **extra):
    p = subprocess.run(command, env=dict(env, **extra), text=True, timeout=140,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    assert p.returncode == int(reject), (command, p.returncode, p.stdout)
    return p.stdout


def mesh_tests(path):
    for stride, fmt in [(24,0),(48,1)]:
        raw = (struct.pack('<6f', 1,2,3,4,5,6) + bytes(stride-24))*3
        index = struct.pack('<3I' if fmt else '<3H',0,1,2)
        good = (f'm_VertexCount: 3\n_typelessdata: {raw.hex()}\nm_IndexFormat: {fmt}\n'
                f'm_IndexBuffer: {index.hex()}y\n')
        path.write_text(good)
        vertices, triangles = unity_mesh(path)
        assert len(vertices)==3 and vertices[-1][-1]==6 and triangles==[(0,1,2)]
        for invalid in [good.replace('Count: 3','Count: 5'), good.replace(f'Format: {fmt}','Format: 3'),
                        good.replace(index.hex()+'y','ff'+index.hex()[2:]+'y')]:
            path.write_text(invalid)
            try:
                unity_mesh(path)
            except ValueError:
                continue
            raise AssertionError('Bad mesh accepted')


with tempfile.TemporaryDirectory() as d:
    temp = Path(d)
    env.update(LICORNUS_PROFILE=str(temp/'profile'), LICORNUS_EXPORT_DIR=str(temp/'export'))
    sdk = build/'sdk'
    app = temp/'app'
    shutil.copytree(build/'app', app, ignore=shutil.ignore_patterns('installed','exports'))
    installed = app/'installed'
    installed.mkdir()
    check = sdk/('check'+ext)
    exe = app/('licornus'+ext)
    mesh_tests(temp/'mesh.asset')
    expected = set()
    for path in sorted([*(app/'bundled').glob('*/game.json'), *(build/'packages').glob('*/game.json')]):
        folder = path.parent
        meta = json.loads(path.read_text())
        role = meta.get('role','game')
        if 'platform' in meta:
            run(check,path,'--manifest',folder.name,native)
            shutil.copytree(folder,installed/folder.name)
        else:
            run(check,path,'--manifest',folder.name)
        expected.add(f'Loaded {role} {folder.name}')
    output = run(exe,'--conformance')
    assert expected == {line for line in output.splitlines() if line.startswith('Loaded ')}, output
    print('PASS  Activated', len(expected), 'discovered games and Studio tools', flush=True)

    for test in ['controller','runtime']:
        binary = temp/(test+ext)
        flags = ['-ldl'] if test=='runtime' and not windows else []
        run('zig','cc','-std=c11','-I'+str(sdk/'include'),f'tests/{test}.c',
            'src/runtime.c','-o',binary,'-lm',*flags)
    run(temp/('controller'+ext))
    fixture = temp/'walker'
    fixture.mkdir()
    (fixture/'game.c').write_text('#define LC_QUERY_MISSING\n' + Path('tests/walker.c').read_text())
    meta = dict(id='walker',title='Walker',instructions='Pick a player',controls='{primary} pick',
                version='1.0',manifestVersion=1,distribution='bundled',min=2,max=2,
                input=dict(look='off',primary='none'),
                requires=dict(licornusApi=1, features=['character.controller','skin.hits'],assets=[]))
    source = fixture/'game.json'
    def resolve():
        source.write_text(json.dumps(meta))
        return run(check,source,'--resolve',fixture.name).splitlines()
    deps = resolve()
    assert len(deps)==len(set(deps))==17 and '+animations.run' in deps and '?sound.wind' in deps
    req = meta['requires']
    meta['optionalAssets']=[f'sound.user_{i}' for i in range(48)]
    assert '?sound.laser' in resolve()
    meta['optionalAssets'].append('sound.extra')
    source.write_text(json.dumps(meta))
    assert 'Too many assets' in run(check,source,'--resolve',fixture.name,reject=True)
    del meta['optionalAssets']
    meta.update(role='studio',studioTools=[],input=dict(primary='none',look='off'))
    resolve()
    meta['studioTools']=['missing']
    source.write_text(json.dumps(meta))
    assert 'Unsupported Studio tool' in run(check,source,'--resolve',fixture.name,reject=True)
    del meta['role'],meta['studioTools']
    req['features'] = ['character.move']
    req['assets'] = ['animations.idle','sound.step1']
    meta['optionalAssets'] = ['animations.run']
    deps = resolve()
    assert '+animations.run' in deps and '+sound.step1' in deps and '?sound.step1' not in deps
    assert not any('shove' in name or 'tackle' in name for name in deps)
    del meta['optionalAssets']
    del req['assets']
    req['features'] = ['character.jump','character.move']
    assert '+animations.run' in resolve()
    assert '+animations.tackle' not in resolve()
    req.update(features=['character.controller','skin.hits'],assets=['sound.step1','sound.tap'])
    resolve()
    audio = fixture/'assets/audio/step1.wav'
    audio.parent.mkdir(parents=True)
    audio.write_bytes(b'not a wave')
    package = [sys.executable,sdk/'package.py',fixture,'--out',installed,'--app',app]
    assert 'incompatible asset' in run(*package,reject=True)
    shutil.copy2(app/'assets/audio/step1.wav',audio)
    files = run(check,source,'--files',fixture.name,fixture)
    assert '+sound.step1\tL\taudio/step1.wav' in files and '+sound.tap\tS\taudio/tap.wav' in files
    run(*package)
    module = installed/'walker'
    installed_meta=module/'game.json'
    contract=json.loads(installed_meta.read_text())
    assert contract['requires']['runtime']==1
    sizes = json.loads(run(check,'--contract'))
    for key in ('runtimeBytes','roundBytes','sceneBytes'):
        assert contract['requires'][key] == sizes[key]
        contract['requires'][key] += 1
        installed_meta.write_text(json.dumps(contract))
        assert f"needs {key} {sizes[key]+1}, installed {sizes[key]}" in run(exe,'--catalog')
        contract['requires'][key] -= 1
    contract['requires']['runtime']=42
    installed_meta.write_text(json.dumps(contract))
    assert 'Incompatible Licornus runtime' in run(exe,'--catalog')
    contract['requires']['runtime']=1
    installed_meta.write_text(json.dumps(contract))
    binary = module/lib
    run(temp/('runtime'+ext),binary)
    print('PASS  One native binary, two runtime implementations, incompatible hosts rejected',flush=True)
    # Compile the two earlier Runtime 1 prefixes. Freeze their byte counts independently
    # of the checker so that moving a field or appending a mandatory slot fails here.
    legacy = temp/'previous'
    shutil.copytree(sdk/'include', legacy)
    header = legacy/'licornus/game.h'
    prior = header.read_text()
    prior = prior[:prior.index('    unsigned itemAction;')] + prior[prior.index('} LcScene;'):]
    prior = prior.replace('    bool fallRequested;', '')
    prior = prior[:prior.index('static inline void lc_item(')] + prior[prior.index('static inline void lc_vitality('):]
    header.write_text(prior)
    table = legacy/'licornus/runtime.def'
    slots = table.read_text()
    former = json.loads(installed_meta.read_text())
    for key in sizes:
        if key != 'runtime':
            del former['requires'][key]
    installed_meta.write_text(json.dumps(former))
    original = binary.read_bytes()
    for boundary, size in [('LC_SERVICE(LcCameraProfile,',240),('LC_SERVICE(LcIntent, lc_player_intent',256)]:
        table.write_text(slots[:slots.index(boundary)])
        unit = temp/'previous.c'
        unit.write_text(Path('tests/walker.c').read_text()+f"""
_Static_assert(sizeof(LcRuntime)=={size} && sizeof(LcRound)==316 && sizeof(LcScene)==47740, "earlier ABI");
""")
        run('zig','cc','-std=c11','-DLC_PACKAGE','-shared','-I'+str(legacy),unit,
            '-o',binary,*([] if windows else ['-fPIC','-lm']))
        assert 'Finished walker' in run(exe,'--test',LC_ONLY='walker')
    binary.write_bytes(original)
    installed_meta.write_text(json.dumps(contract))
    print('PASS  Both prior Runtime 1 prefixes, legacy metadata and current size requirements',flush=True)
    wave = module/'assets/audio/step1.wav'
    wave.write_bytes(b'broken')
    assert 'Incompatible sound.step1' in run(exe,'--catalog')
    shutil.copy2(audio,wave)
    run(exe,'--test',LC_ONLY='walker')
    clip = app/'assets/animations/run.clip'
    clip.rename(temp/'run.clip')
    assert 'Missing animations.run' in run(exe,'--catalog')
    assert 'incompatible asset' in run(*package[:-4],'--out',temp/'missing','--app',app,reject=True)
    (temp/'run.clip').rename(clip)
    if args.render:
        out = run(exe,'--smoke',LC_SKIN_TEST='walker',LC_TAP_TEST='1')
        assert 'Practice skin hit passed' in out, out
        for bad in ['absent_part','absent_pose']:
            assert out.count(bad)==1, out
    print('PASS  Implied assets, overrides, WAV decoding, safe missing assets and practice',flush=True)
