"""Validate every generated game-state field without running a game or renderer."""
from pathlib import Path
import argparse
import ctypes
import json
import os
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from build import DEFAULT_SDK
from tools.snapshots import prepare_game
from tools.package import compile_game

parser = argparse.ArgumentParser()
parser.add_argument('--sdk', type=Path, default=DEFAULT_SDK)
args = parser.parse_args()
sdk = args.sdk.resolve()
compiler = ['zig', 'cc', '-std=c11', '-DLC_PACKAGE', '-O2', '-I'+str(ROOT/'include')]
env = dict(os.environ, FW_TEST_OFFSCREEN='1', SDL_AUDIO_DRIVER='dummy')
with tempfile.TemporaryDirectory(prefix='licornus-snapshot-test-') as tmp:
    tmp = Path(tmp)
    for source in sorted((ROOT/'games').glob('*/game.c')):
        folder = source.parent
        directory = tmp/folder.name
        wrapper = prepare_game(folder, directory, compiler, sdk/'tools', 'test_snapshot')
        rows = [x for x in (directory/'fields.txt').read_text().splitlines() if not x.endswith(' registry')]
        root = rows[0].split('.')[0]
        fields = []
        for row in rows:
            path = row.split()[0].split('.', 1)[1]
            fields.append(re.sub(r'\[(\d+)\]', '[0]', path))
            if '[' in path:
                fields.append(re.sub(r'\[(\d+)\]', lambda m: '['+str(int(m[1])-1)+']', path))
        changes = '\n'.join('    CHECK_FIELD('+field+');' for field in fields)
        harness = directory/'verify.c'
        harness.write_text(f'''#include "game_snapshot.c"
#include <stdio.h>
#include <stdlib.h>
static uint64_t checksum, bytes;
static bool put(void *context, const void *data, size_t size) {{
    (void)context;
    const uint8_t *p = data;
    for (size_t i = 0; i < size; ++i) checksum = (checksum ^ p[i]) * UINT64_C(1099511628211);
    bytes += size;
    return true;
}}
static uint64_t encode(const {root} *state) {{
    checksum = UINT64_C(14695981039346656037); bytes = 0;
    size_t expected = test_snapshot(NULL, NULL, NULL);
    if (test_snapshot(state, put, NULL) != expected || bytes != expected) abort();
    return checksum;
}}
static bool reject(void *ctx, const void *data, size_t size) {{ (void)ctx; (void)data; (void)size; return false; }}
int main(void) {{
    {root} *state = calloc(1, sizeof *state), *before = malloc(sizeof *before);
    if (!state || !before) return 2;
    uint64_t baseline = encode(state);
#define CHECK_FIELD(field) do {{ \\
    state->field = 1; memcpy(before, state, sizeof *state); \\
    if (encode(state) == baseline || memcmp(before, state, sizeof *state)) {{ \\
        fprintf(stderr, "Missing or mutated field: %s\\n", #field); return 1; }} \\
    state->field = 0; \\
}} while (0)
{changes}
    if (test_snapshot(state, reject, NULL)) return 1;
    printf("PASS {folder.name}: %zu encoded bytes, {len(fields)} scalar/array checks, read-only\\n", test_snapshot(NULL,NULL,NULL));
    free(before); free(state);
    return 0;
}}
''')
        exe = directory/'verify'
        subprocess.run([*compiler, str(harness), '-lm', '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True, env=env)
    # Exercise the exported SDK's package path and actual shared-library symbol.
    folder = ROOT/'games/quick_tap'
    package = tmp/'package'
    package.mkdir()
    compile_game(folder, json.loads((folder/'game.json').read_text()), package, False, compiler, sdk/'tools')
    lib = ctypes.CDLL(str(package/'game.so'))
    fn = lib.licornus_network_snapshot
    fn.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p]
    fn.restype = ctypes.c_size_t
    assert fn(None, None, None) > 8
    print('PASS packaged game exports its generated snapshot encoder')
