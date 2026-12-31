#!/usr/bin/env python3
"""Inventory GameJam's canonical game tree without opening Unity or editing it."""
import argparse
import json
from pathlib import Path
import re
import subprocess

PATTERNS = {
    'rpc': r'\[(?:ServerRpc|ClientRpc|Rpc)\b',
    'variables': r'\bNetworkVariable\s*<',
    'lists': r'\bNetworkList\s*<|\bToadNetworkList\s*<',
    'serializers': r'\bvoid\s+NetworkSerialize\s*<',
    'messages': r'\bSendNamedMessage\s*\(',
    'buffers': r'new\s+FastBufferWriter\s*\(',
}


def audit(root):
    tree = root/'Assets/MiniGames'
    rows = []
    for game in sorted(p for p in tree.iterdir() if p.is_dir()):
        files = [p for p in sorted(game.rglob('*.cs'))
                 if not {'Tests', 'Editor'}.intersection(p.parts) and '.EditorHarness.' not in p.name]
        counts = dict.fromkeys(PATTERNS, 0)
        sources, bounds, modes = [], [], set()
        for path in files:
            text = path.read_text(errors='replace')
            hits = {key: len(re.findall(pattern, text)) for key, pattern in PATTERNS.items()}
            for key, value in hits.items():
                counts[key] += value
            if any(hits.values()):
                evidence = []
                for number, line in enumerate(text.splitlines(), 1):
                    if any(re.search(pattern, line) for pattern in PATTERNS.values()):
                        evidence.append(number)
                sources.append(dict(path=path.relative_to(root).as_posix(), counts=hits, lines=evidence))
            for number, line in enumerate(text.splitlines(), 1):
                if re.search(r'\b(?:MaxPlayers|MaximumPlayers|ObjectsPerPacket)\s*=|serialized bytes|MTU|SnapshotInterval', line):
                    bounds.append(dict(path=path.relative_to(root).as_posix(), line=number, text=line.strip()))
            parts = path.relative_to(game).parts
            if 'Modes' in parts:
                modes.add(parts[parts.index('Modes') + 1])
        rows.append(dict(game=game.name, source_files=len(files), counts=counts,
                         modes=sorted(modes), bounds=bounds, sources=sources))
    revision = subprocess.check_output(['git', '-C', str(root), 'rev-parse', 'HEAD'], text=True).strip()
    dirty = bool(subprocess.check_output(['git', '-C', str(root), 'status', '--porcelain', '--untracked-files=no'], text=True))
    return dict(repository='GameJam2026', revision=revision, tracked_working_tree_changes=dirty,
                scope='Canonical Assets/MiniGames only; includes nested modes, excludes Editor and Tests. '
                      'Counts are source occurrences, not packet measurements or unique wire messages.',
                games=rows)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('gamejam', type=Path)
    cli.add_argument('--out', type=Path, required=True)
    args = cli.parse_args()
    result = audit(args.gamejam.resolve())
    args.out.write_text(json.dumps(result, indent=2) + '\n')
    print(f"Inventoried {len(result['games'])} game folders and "
          f"{sum(g['source_files'] for g in result['games'])} C# source files: {args.out}")
