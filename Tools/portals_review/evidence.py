"""Archive evidence from a single completed cook, without retouching the image content.
Usage: evidence.py review-dir baseline-dir photos-dir reports/index.json output-dir
review-dir contains ui-720/ui-540, old-watch, gallery, route. baseline-dir is the reference
gallery; photos-dir is the previous packaged walk-film/frames. Requires Pillow.
"""
from pathlib import Path
import sys,json,shutil
from PIL import Image,ImageDraw


def sheet(pairs, target):
    sheet=Image.new('RGB',(1040,len(pairs)*315),'#191b1f'); pen=ImageDraw.Draw(sheet)
    for j,(caption,old,new) in enumerate(pairs):
        for i,p in enumerate([old,new]):
            with Image.open(p) as im:
                assert im.size==(1280,720), p
                sheet.paste(im.convert('RGB').resize((520,292),Image.Resampling.LANCZOS),(520*i,315*j))
            pen.text((520*i+12,315*j+297), ('AFTER' if i else 'BEFORE')+'   /   '+caption,fill='#e8e5d9')
    sheet.save(target,quality=93,subsampling=0)


if __name__=='__main__':
    r,base,photos,tests,out=map(Path,sys.argv[1:]);out.mkdir(exist_ok=True,parents=True)
    ids=[];checks={}
    for name in ('ui-720','ui-540','old-watch','gallery','route'):
        ids.append(json.loads((r/name/'archive-identity.json').read_text())); flag=(r/name/'result.txt').read_text().strip(); assert flag.startswith('PASS '), flag; checks[name]=flag
    assert all(i==ids[0] for i in ids)
    for name,size in [('ui-720',(1280,720)),('ui-540',(960,540))]:
        for shot in ['three-watches','long-night-ready','pause']:
            p=r/name/(shot+'.png');im=Image.open(p); assert im.size==size; im.verify()
        shutil.copy2(r/name/'three-watches.png',out/('three-watches-'+str(size[1])+'.png'))
    # In this QA path "new watch" was cancelled. The user-facing old save stays unchanged on disk.
    source=Path(__file__).resolve().parents[1]/'cinematic_review/route-checkpoint.json'
    assert json.loads(source.read_text())==json.loads((r/'old-watch/profile/checkpoint.json').read_text())
    assert (r/'gallery/views.csv').read_bytes()==(base/'views.csv').read_bytes()
    names=['chapel-steps','chapel-pews','chapel-pew-seam','gatehouse-reveal']
    sheet([(n,base/(n+'.png'),r/'gallery'/(n+'.png')) for n in names],out/'material-views.jpg')
    sheet([(f'PLAYER FRAME {f}',photos/f'{f:05d}.png',r/'route/walk-film/frames'/f'{f:05d}.png') for f in [25,405,465,694]],out/'route-comparison.jpg')
    suite=json.loads(tests.read_text(encoding='utf-8-sig')); assert all(t['state']=='Success' for t in suite['tests']); entries=[e['event']['message'] for t in suite['tests'] for e in t.get('entries',[])]; messages=[m for m in entries if 'ASH_DOORWAY_LENS' in m or 'WATCH_REPLAY' in m]; assert len(messages)==4, messages
    (out/'review.json').write_text(json.dumps({'automation_tests':len(suite['tests']),'automation_report':str(tests.resolve()),'results':checks,'automation_details':messages,'cook_identity':ids[0]},ensure_ascii=False,indent=2)+'\n')
