"""Validate SDK 7 tutorial metadata using the exported checker."""
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile

check=Path(sys.argv[1]).resolve()
base={"manifestVersion":1,"id":"guide","title":"Guide","version":"1","instructions":"Try it",
      "controls":"{action}","min":2,"max":12,"distribution":"package",
      "cinematic":{"policy":"first_per_session"},
      "tutorial":{"objective":"Learn","blocks":[{"type":"control","binding":"{action}","gesture":"hold"},
                  {"type":"image","image":"diagram","text":"An accessible caption"}]},
      "requires":{"licornusApi":7,"features":[],"assets":["images.diagram"]}}
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)/'guide/game.json';path.parent.mkdir()
    def validate(doc, expected=True):
        path.write_text(json.dumps(doc))
        result=subprocess.run([check,path,'--manifest','guide'],capture_output=True,text=True)
        assert (result.returncode==0)==expected,result.stderr
    validate(base)
    m=copy.deepcopy(base);m['max']=20;validate(m)
    for change in [lambda m:m['cinematic'].update(policy='always'),
                   lambda m:m.update(max=21),
                   lambda m:m['requires'].update(licornusApi=1),
                   lambda m:m['tutorial'].update(blocks=[{'type':'unknown'}]),
                   lambda m:m['tutorial']['blocks'][0].update(gesture='double'),
                   lambda m:m['tutorial']['blocks'][0].update(binding='x'*96),
                   lambda m:m['tutorial']['blocks'][1].update(image='missing'),
                   lambda m:m['tutorial'].update(blocks=[{'type':'image'}]),
                   lambda m:m['tutorial'].update(blocks=[{'type':'text'}]*65),
                   lambda m:m['requires'].update(assets=[f'images.i{k}' for k in range(17)])]:
        m=copy.deepcopy(base);change(m);validate(m,False)
    m=copy.deepcopy(base);m['tutorial']['blocks']=[{'type':'text','text':'Valid'}]*64;validate(m)
print('Tutorial metadata bounds, image declarations and SDK requirements passed')
