from pathlib import Path
import sys
folder = Path(__file__).resolve().parent
sys.path.insert(0,str(folder.parents[1]/'tools'))
from parts import Library, cylinder
from gamejam import import_media
from animations import export

import_media(folder,Path(sys.argv[1]))
export(folder.parents[1],game=folder.name)
lib = Library()
cylinder(lib,'table',sides=40)
verts = [(0,0,0),(-.21,.24,0),(-.08,.24,0),(-.08,.51,0),(.08,.51,0),(.08,.24,0),(.21,.24,0)]
lib.add('pointer',verts,[(0,0,1)]*7,[(0,6,1),(2,5,4),(2,4,3)],rough=.5)
lib.save(folder/'assets/table.glb')
