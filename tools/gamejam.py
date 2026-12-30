"""Build a game folder's menu image, tutorial reference, PCM cues and optional local music."""
from pathlib import Path
import json
import subprocess
import sys

from sounds import convert


def import_media(folder, project, assets=None):
    assets = assets or folder / 'assets'
    media = json.loads((folder / 'media.json').read_text())
    if 'screenshot' in media:
        source = project / 'Assets' / media['screenshot']
        images = assets / 'images'
        images.mkdir(exist_ok=True, parents=True)
        ff = ['ffmpeg', '-nostdin', '-v', 'error', '-y', '-i', source]
        subprocess.run([*ff, '-vf', 'scale=192:108:flags=lanczos', '-pix_fmt', 'gray',
                        '-f', 'rawvideo', '-frames:v', '1', assets/'cover.r8'], check=True)
        subprocess.run([*ff, '-vf', 'scale=min(960\\,iw):-2', '-frames:v', '1',
                        images/'tutorial.png'], check=True)
    if (folder/'sounds.json').is_file():
        convert(folder, project, assets)
    tracks = list(enumerate(media.get('tracks', []), 1))
    if 'music' in media:
        tracks.append(('', media['music']))
    for slot, track in tracks:
        audio = assets / 'audio'
        audio.mkdir(exist_ok=True, parents=True)
        # Bake optional loop overlap once. The host can then loop a single voice.
        filters = []
        if slot and media.get('loop_ms'):
            overlap = media['loop_ms'][slot-1]/1000
            if overlap:
                filters = ['-filter_complex',
                    f'[0:a]asplit[head][body];[head]atrim=end={overlap},asetpts=PTS-STARTPTS[a];'
                    f'[body]atrim=start={overlap},asetpts=PTS-STARTPTS[b];[b][a]acrossfade=d={overlap}']
        subprocess.run(['ffmpeg', '-nostdin', '-v', 'error', '-y', '-i', project/'Assets'/track, *filters,
                        '-vn', '-ar', '48000', '-ac', '2', '-c:a', 'libvorbis', '-q:a', '4', '-fflags', '+bitexact',
                        audio/f'music{slot}.ogg'], check=True)


if __name__ == '__main__':
    import_media(Path(sys.argv[1]), Path(sys.argv[2]))
