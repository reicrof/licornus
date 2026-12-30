"""Pack the project-owned logo previews and generate the picker labels."""
import sys,subprocess,re,json
from pathlib import Path
root=Path(sys.argv[1])/'Assets'
logos=root/'Resources/PlayerLogos'
names=['DragolicornusPicker','IMN1','IMNChaletXII','GoldenLegion','BitConnect','Beaus','UdeS','GIJoe','Peepoodoo','KungFury','Eggplant','He-Man-Wink']
tiles = bytearray()
for name in names:
    tile = subprocess.check_output([
        'ffmpeg', '-loglevel', 'error', '-i', logos/(name+'.png'), '-vf',
        'format=rgba,scale=128:128:force_original_aspect_ratio=decrease:flags=lanczos,'
        'pad=128:128:(ow-iw)/2:(oh-ih)/2:color=black@0,format=rgba',
        '-frames:v','1','-f','rawvideo','-'])
    assert len(tile) == 128*128*4
    tiles.extend(tile)
subprocess.run(['ffmpeg','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgba',
                '-s','128x128','-i','-','-vf','tile=4x3','-frames:v','1',
                'assets/characters/logos.png'], input=tiles, check=True)
src=(root/'Scripts/Core/FacialHairCatalog.cs').read_text()
labels=re.findall(r'"([^"]+)"|(?:\b(null)\b)',src.split('static readonly string[] Names')[1].split('};')[0])
with open('src/catalog_names.h','w') as out:
    print('#pragma once',file=out)
    for key in ['Beards','Mustaches']:
        ids=[int(x) for x in re.search(key+r'\s*=\s*\{(.*?)\}',src)[1].split(',')]
        print('static const int '+key+'[] = {'+', '.join(map(str,ids))+'};',file=out)
    print('static const char*const facial_names[] = {'+', '.join(json.dumps(s) for s,_ in labels)+'};',file=out)
    print('static const char*const logo_names[] = {"Off",'+', '.join(json.dumps(s) for s in names)+'};',file=out)
