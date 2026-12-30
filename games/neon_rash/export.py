"""Convert the original Ion Equipment streams into a named Fieldwork part library."""
from pathlib import Path
import struct,sys
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools"))
from parts import Library
src=Path(sys.argv[1])/'Assets/MiniGames/Ultimatron/Resources'
lib=Library()
for part in ['Bike','Disc']:
    with (src/('Ion'+part+'.bytes')).open('rb') as f:
        n,sections=struct.unpack('<ii',f.read(8))
        v=list(struct.iter_unpack('<3f3h2fBB',f.read(28*n)))
        for j in range(sections):
            size=struct.unpack('<i',f.read(4))[0]
            order={}; triangles=[]
            for a,b,c in struct.iter_unpack('<III',f.read(4*size)):
                triangles.append([order.setdefault(i,len(order)) for i in (a,c,b)])
            lib.add(part.lower()+str(j),
                    [(-v[i][0],v[i][1],v[i][2]) for i in order],
                    [(-v[i][3]/32767,v[i][4]/32767,v[i][5]/32767) for i in order],
                    triangles,metal=.3,rough=.36)
lib.save(Path(__file__).parent/'assets/ion.glb')
