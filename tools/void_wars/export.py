"""Rebuild the exact pilot assignments and media from the supplied Unity project."""
import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

here = Path(__file__).resolve().parent
sys.path.insert(0, str(here.parent))
assets = here.parents[1] / "assets/collections/void_wars"
from gamejam import import_media

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("project", type=Path, help="GameJam2026 checkout for shared assets and VoidWars")
parser.add_argument("--teams", type=Path, help="VoidWars Teams checkout for its separate menu images")
args = parser.parse_args()
project = args.project
menus = {"void_wars": project}
if args.teams:
    menus["void_wars_teams"] = args.teams
for mode, checkout in menus.items():
    recipe = here.parents[1] / "games" / mode / "media.json"
    if recipe.is_file() and not (checkout / "Assets" / json.loads(recipe.read_text())["screenshot"]).is_file():
        parser.error(f"Missing {mode} screenshot in {checkout}")
source = project / 'Assets/MiniGames/VoidWars'
prefab = (source/'Prefabs/VoidWarsBoard.prefab').read_text()
files = {}
for meta in source.rglob('*.meta'):
    guid = re.search(r'^guid: (\w+)', meta.read_text(), re.M)
    if guid:
        files[guid[1]] = meta.with_suffix('').relative_to(source).as_posix()
def refs(block, kind):
    return [files[x] for x in re.findall(r'fileID: '+kind+r', guid: (\w+)',block)]
clips, portraits = prefab.split('  characters:\n')
effects = dict(zip('shot hit hit killed boom crack coin buy warp back thrust music alarm beam bomb pull'.split(),
                   refs(clips, '8300000'), strict=True))
del effects['music']
for i, block in enumerate(portraits.split('  - color:')[1:]):
    voices = refs(block, '8300000')
    if i == 3:  # Frog has two additional greetings.
        voices = voices[:2] + voices[4:] + voices[2:4]
    assert len(voices) == (12 if i == 3 else 10)
    effects.update({f'v{i}{k}': file for k, file in enumerate(voices)})
    for k, file in enumerate(refs(block, '2800000')):
        target = assets/f'images/p{i}{k}.png'
        target.parent.mkdir(exist_ok=True, parents=True)
        subprocess.run(['ffmpeg','-nostdin','-v','error','-y','-i',source/file,'-vf',
                        'scale=512:512:force_original_aspect_ratio=decrease:flags=lanczos',target], check=True)
gain = dict(beam=0,shot=-10,hit=-7,crack=-9,thrust=-15)
(here/'sounds.json').write_text(json.dumps(dict(source="VoidWars",effects=effects,gain_db=gain),indent=2)+'\n')
import_media(here, project, assets)
for mode, checkout in menus.items():
    folder = here.parents[1] / 'games' / mode
    if (folder / 'media.json').exists():
        import_media(folder, checkout)
