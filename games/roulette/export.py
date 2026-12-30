"""Rebuild audio, card art and the seated takes against the common rig."""
from pathlib import Path
import sys
import subprocess

folder = Path(__file__).resolve().parent
sys.path.insert(0, str(folder.parents[1]/'tools'))
from gamejam import import_media
from animations import export

project = Path(sys.argv[1])
if "--display" not in sys.argv: import_media(folder, project)
ui = project/'Assets/MiniGames/Roulette/Resources/UI'
sources = {k: next((ui/'roulette-card-art').glob(f'{i:02d}-*.png'))
           for i, k in enumerate(['back','peek','skip','live','dummy',None,'shuffle','super','taunt','ammo']) if k}
sources['trigger'] = ui/'roulette-pull-trigger.png'
for key, file in [('cyl8','cylinder-8'),('cyl10','cylinder-10'),('used','state-used'),('unknown','state-unknown')]:
    sources[key] = ui/f'roulette-cylinder-art/{file}.png'
stock=project/'Assets/Shared/StandoffReuse/Resources/UI/roulette-cylinder-art'
sources['cyl6']=stock/'cylinder-6.png'
for key in ('empty','live','brass'):
    sources['slot'+key]=stock/('state-'+key+'.png')
for count in (6,8,10):
    # Nine phases through one chamber pitch. The markers stay upright.
    subprocess.run(['ffmpeg','-nostdin','-v','error','-y','-loop','1','-i',sources['cyl'+str(count)],'-vf',
                    f'format=rgba,scale=340:340,rotate=-2*PI*n/{count*9}:c=none,scale=170:170:flags=lanczos,tile=3x3,pad=512:512:0:0:color=black@0',
                    '-frames:v','1',folder/f'assets/images/spin{count}.png'],check=True)
for key, source in sources.items():
    if '--display' in sys.argv and key not in ('cyl6','slotempty','slotlive','slotbrass'):continue
    subprocess.run(['ffmpeg','-nostdin','-v','error','-y','-i',source,'-vf',
                    'scale=512:512:force_original_aspect_ratio=decrease:flags=lanczos',
                    '-frames:v','1',folder/f'assets/images/{key}.png'],check=True)
export(folder.parents[1],game=folder.name)
