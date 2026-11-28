"""Make immutable gallery inputs for either binary, using the existing dusk save schema."""
import json,sys
from pathlib import Path
out=Path(sys.argv[1]);out.mkdir(exist_ok=True,parents=True); tools=Path(__file__).resolve().parents[1]
views=(tools/'vesper_review/views.csv').read_text().splitlines();(out/'dusk-to-night.csv').write_text('\n'.join(['settle%02d,'%i+views[2].split(',',1)[1] for i in range(46)]+views[1:])+'\n')
cp=json.loads((tools/'cinematic_review/route-checkpoint.json').read_text());cp['dusk']['doors']['gatehouse']=False;cp['dusk']['bolted']=True;(out/'hearth-checkpoint.json').write_text(json.dumps(cp)+'\n')
