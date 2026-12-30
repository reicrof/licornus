"""Build canonical game-state writers from the same C declarations as a package."""
from pathlib import Path
import json
import re
import subprocess


def codec(source, roots, directory, compiler, tools):
    directory = Path(directory).resolve()
    directory.mkdir(parents=True, exist_ok=True)
    source, tools = Path(source).resolve(), Path(tools).resolve()
    translated = directory / 'state.zig'
    flags, target = [], []
    args = iter(compiler[2:])
    for flag in args:
        if flag == '-target': target += [flag, next(args)]
        elif flag.startswith('-I'): target.append('-I'+str(Path(flag[2:]).resolve()))
        elif not flag.startswith(('-O', '-g')): flags.append(flag)
    with translated.open('w') as out:
        subprocess.run([compiler[0], 'translate-c', '-lc', *target, '-cflags', *flags, '--', str(source)],
                       stdout=out, check=True)
    # Reflection needs declarations only; exported translated C function bodies
    # would otherwise be compiled even though this executable never calls them.
    translated.write_text(translated.read_text().replace('pub export ', 'pub '))
    options = directory / 'options.zig'
    options.write_text('pub const root = '+json.dumps(roots)+';\n')
    scan = directory / 'scan'
    subprocess.run([compiler[0], 'build-exe', '-OReleaseSmall', '--dep', 'entities', '--dep', 'options',
                    '-Mroot='+str(tools/'zig/world_generate.zig'), '-Mentities='+str(translated),
                    '-Moptions='+str(options), '-lc', '-femit-bin='+str(scan)], check=True)
    fields = directory / 'fields.txt'
    with fields.open('w') as out:
        subprocess.run([str(scan)], stdout=out, check=True)
    header = directory / 'fieldwork_snapshots.h'
    import sys
    subprocess.run([sys.executable, '-B', str(tools/'snapshot_codegen.py'), str(fields), str(header)], check=True)
    return header


def prepare_game(folder, directory, compiler, tools, symbol):
    folder = Path(folder).resolve()
    source = folder/'game.c'
    # The documented module contract uses sizeof(State). Reject ambiguity rather
    # than silently omitting fields or substituting an allocation size.
    names = set(re.findall(r'\.state_size\s*=\s*sizeof\s*\(\s*(\w+)\s*\)', source.read_text()))
    if len(names) != 1:
        raise ValueError(f'{folder}: snapshot generation requires one named sizeof(State) game record')
    root = names.pop()
    header = codec(source, root, directory, compiler, tools)
    wrapper = header.parent/'game_snapshot.c'
    wrapper.write_text(f'''#include {json.dumps(str(source))}
#include "fieldwork_snapshots.h"
LC_PUBLIC size_t {symbol}(const void *state, bool (*put)(void *, const void *, size_t), void *context) {{
    if (!put) return FW_SNAPSHOT_{root}_BYTES;
    return state && fw_snapshot_{root}(state, put, context) ? FW_SNAPSHOT_{root}_BYTES : 0;
}}
''')
    return wrapper
