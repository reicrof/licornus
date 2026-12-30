#!/usr/bin/env python3
"""Regenerate independent movement clips from the exported rig and hand poses."""
import argparse
import json
from pathlib import Path
import runpy
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from motion import Motion, samples


def export(root, recovery_only=False, *, game=None):
    root = Path(root)
    raw = (root/'assets/characters/humanoid.glb').read_bytes()
    doc = json.loads(raw[20:20+struct.unpack_from('<I', raw, 12)[0]])
    parents = {child: i for i, node in enumerate(doc['nodes']) for child in node.get('children', [])}
    nodes = {doc['nodes'][i]['name']: dict(translation=doc['nodes'][i]['translation'],
             parent=doc['nodes'][parents[i]]['name'] if i in parents else '-') for i in doc['skins'][0]['joints']}
    hands = {}
    shared = root/'assets/animations'
    for name in ('relaxed', 'open', 'closed', 'fist', 'narrow_grip', 'point'):
        lines = (shared/(name+'.clip')).read_text().splitlines()
        hands[name] = {row[0]: tuple(map(float, row[2:6])) for line in lines[1:] if (row := line.split())}
    motion = Motion(nodes, hands)

    def write(folder, name, duration, frames):
        channels = list(dict.fromkeys(key for frame in frames for key in frame))
        if not 1 <= len(frames) <= 48 or duration <= 0:
            raise ValueError(f'Invalid timing for {name}')
        lines = [f'{duration:g} {len(frames)}']
        for key in channels:
            translation = key.startswith('@translation:')
            bone = key.split(':', 1)[-1]
            if bone not in nodes or any(key not in frame for frame in frames):
                raise ValueError(f'Incomplete or unknown track {key} in {name}')
            prefix = '@translation ' if translation else ''
            values = ' '.join(f'{v:.7g}' for frame in frames for v in frame[key])
            lines.append(f'{prefix}{bone} {nodes[bone]["parent"]} {values}')
        folder.mkdir(parents=True, exist_ok=True)
        (folder/(name+'.clip')).write_text('\n'.join(lines)+'\n')

    def export_game(exporter):
        runpy.run_path(str(exporter))['export'](
            motion, lambda name, duration, frames: write(exporter.parent/'assets/animations', name, duration, frames))

    if game:
        export_game(root/'games'/game/'export_clips.py')
        return
    from recovery_clips import export as recovery_clips
    recovery_clips(motion, lambda name, duration, frames: write(shared, name, duration, frames))
    if recovery_only:
        return
    write(shared, 'idle', 3, samples(motion.idle, 33))
    write(shared, 'run', .5, samples(motion.run, 46))
    from walk_clips import export as walk_clips
    walk_clips(motion, lambda name, duration, frames: write(shared, name, duration, frames))
    from character_clips import export as character_clips
    character_clips(motion, lambda name, duration, frames: write(shared, name, duration, frames))
    for exporter in sorted((root/'games').glob('*/export_clips.py')):
        export_game(exporter)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--recovery-only', action='store_true')
    args = parser.parse_args()
    export(args.root, args.recovery_only)
