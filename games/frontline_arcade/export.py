"""Render the supplied FrontlineSynth recipes with a PCM sink in place of Unity."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

folder=Path(__file__).resolve().parent
sys.path.insert(0,str(folder.parents[1]/'tools'))
from gamejam import import_media
project,mono=map(Path,sys.argv[1:3])
assets=folder/'assets'
source=project/'Assets/MiniGames/Frontline/Scripts'
import_media(folder,project)
levels = dict(RiflePlayer=.87,RifleEnemy=.44,Bolt=.5,ReloadLoad=.55,BotDown=.48,Hit=.65,
              Clang=.45,Whiz=.45,ShellWhistle=.65,Explosion=.8,OfficerWhistle=.5,
              Victory=.6,Round=.5,Throw=.55,Parachute=.55,LewisShot=.65,
              Gear=.48,GrenadeBlast=.85,DigDone=.64,Heartbeat=.3,Dirt=.35)
audio=(source/'FrontlineAudio.cs').read_text()
with tempfile.TemporaryDirectory() as tmp:
    base=Path(tmp)
    exe=base/'Sounds.exe'
    program=base/'Sounds.cs'
    cues=[]
    with program.open('w') as f:
        f.write('using GameJam.FrontlineSandbox;class Sounds {static void Main() {\n')
        for key,volume in levels.items():
            calls=audio.split('Kind.'+key+'] = C(',1)[1].split(';',1)[0]
            for index,call in enumerate(re.findall(r'FrontlineSynth\.\w+\([^)]+\)',calls)):
                cue=key.lower()+str(index)
                cues.append(cue)
                f.write(f'{call}.Save("{cue}",{volume}f);\n')
        f.write('}}\n')
    subprocess.run([mono/'bin/mono',mono/'lib/mono/4.5/csc.exe','-nologo','-out:'+str(exe),program,
                    folder/'AudioClip.cs',source/'FrontlineSynth.cs'],check=True)
    subprocess.run([mono/'bin/mono',exe],cwd=base,check=True)
    for cue in cues:
        raw,=(base.glob(cue+'.*.raw'))
        subprocess.run(['ffmpeg','-v','error','-y','-f','f32le','-ar',raw.name.split('.')[1],
                        '-i',raw,'-ar','48000','-ac','1','-fflags','+bitexact',assets/f'audio/{cue}.wav'],check=True)
    print(' '.join(cues))
