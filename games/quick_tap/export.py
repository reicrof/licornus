"""Reimport Quick Tap from the Unity mesh assets."""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools"))
from parts import Library, unity_mesh

src = Path(sys.argv[1])/"Assets/MiniGames/QuickTap/Art"
lib = Library()


def unity(name,path,metal,rough):
    vertices, triangles = unity_mesh(path)
    lib.add(name,[(-x,y,z) for x,y,z,*_ in vertices],
            [(-x,y,z) for *_,x,y,z in vertices],
            [(a,c,b) for a,b,c in triangles],metal=metal,rough=rough)


unity("cap",src/"Golden_button___click_here 1.asset",.7,.23)
unity("base",src/"Golden_button_base 1.asset",.64,.34)
for pattern in ("Crown*.asset","Tapered_crown*.asset"):
    for path in sorted(src.glob(pattern)):
        unity("crown",path,.75,.25)
lib.save(Path(__file__).parent/"assets/stage.glb")
