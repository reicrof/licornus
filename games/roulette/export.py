"""Rebuild audio, card art and the seated takes against the common rig."""
from pathlib import Path
import sys
import subprocess

folder = Path(__file__).resolve().parent
sys.path.insert(0, str(folder.parents[1]/'tools'))
from gamejam import import_media
from animations import export

project = Path(sys.argv[1])
import_media(folder, project)
ui = project/'Assets/MiniGames/Roulette/Resources/UI'
sources = {k: next((ui/'roulette-card-art').glob(f'{i:02d}-*.png'))
           for i, k in enumerate(['back','peek','skip','live','dummy',None,'shuffle','super','taunt','ammo']) if k}
sources['trigger'] = ui/'roulette-pull-trigger.png'
for key, file in [('cyl8','cylinder-8'),('cyl10','cylinder-10'),('used','state-used'),('unknown','state-unknown')]:
    sources[key] = ui/f'roulette-cylinder-art/{file}.png'
for key, source in sources.items():
    subprocess.run(['ffmpeg','-nostdin','-v','error','-y','-i',source,'-vf',
                    'scale=512:512:force_original_aspect_ratio=decrease:flags=lanczos',
                    '-frames:v','1',folder/f'assets/images/{key}.png'],check=True)
export(folder.parents[1],game=folder.name)
