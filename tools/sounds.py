"""Convert a host or game list of GameJam sound effects to Fieldwork PCM."""
import json
from pathlib import Path
import subprocess
import sys


def convert(folder, project, assets=None):
    spec = json.loads((folder / "sounds.json").read_text())
    source = project / "Assets/MiniGames" / spec["source"]
    out = (assets or folder / "assets") / "audio"
    out.mkdir(parents=True, exist_ok=True)
    gain = {"step": -13, "land": -7, "trip": -7, "cry": -8, "flame": -8, "beep": -7,
            "armed": -9, "door": -4, "wind": -5, "laser": -6, "press": -4}
    for name, file in spec["effects"].items():
        db = spec.get("gain_db", {}).get(name, gain.get(name.rstrip("0123456789"), -3))
        start = spec.get("trim_start", {}).get(name, 0)
        filters = f"volume={db}dB"
        duration = spec.get("duration", {}).get(name)
        if duration:
            filters += f",atrim=duration={duration},afade=t=out:st={max(0,duration-.05)}:d=0.05"
        if db > 0:
            # Raise quiet dialogue without clipping its loudest syllables.
            filters += ",alimiter=limit=0.95:level=false:latency=true"
        subprocess.run(["ffmpeg", "-nostdin", "-y", "-loglevel", "error", "-i", source / file,
                        "-ss", str(start), "-ac", "1", "-ar", "48000", "-af", filters, "-c:a", "pcm_s16le",
                        out / (name + ".wav")], check=True)


if __name__ == "__main__":
    convert(Path(sys.argv[1]), Path(sys.argv[2]))
