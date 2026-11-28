"""Export only real packaged frames, and fail closed on incomplete/mismatched captures."""
import csv,json,re,shutil,subprocess,sys
from pathlib import Path
src,out=map(Path,sys.argv[1:3]);out.mkdir(exist_ok=True,parents=True)
runs=['stage','encounter','board','board-540','wall'];identity=(src/'stage/archive-identity.json').read_bytes()
for d in runs:
 assert (src/d/'result.txt').read_text().startswith('PASS '),d
 assert (src/d/'archive-identity.json').read_bytes()==identity,d
 log=(src/d/'game.log').read_text(errors='replace');assert ('ASH_TRIPO_SHADE grey SK_TripoGreyHands bones=61' in log and 'ASH_TRIPO_SHADE black tripo-ash-wraith bones=41' in log),d
 assert not re.search('Failed to compile Material|Default Material will be used in game|Fatal error:',log,re.I),d
rows=list(csv.DictReader((src/'stage/poses.csv').open()));files=sorted((src/'stage/film').glob('*.png'));assert len(rows)==len(files)==121
assert all(p.stem==f'{i:04}' for i,p in enumerate(files));assert all({0,3,4,5,6,9}<=set(int(r[c+'_mode']) for r in rows) for c in ['grey','black'])
peak=max(int(r['live_particles']) for r in rows); assert 10<peak<=224;assert all(max(float(r[c+'_grade']) for r in rows)>.05 for c in ['silver','soot'])
for f in ('poses.csv','archive-identity.json'):shutil.copyfile(src/'stage'/f,out/f)
for source,name in [('board/duty-order.png','duty-order-720.png'),('board-540/duty-order.png','duty-order-540.png'),('wall/posted-notice.png','posted-notice.png'),('encounter/live-warning.png','live-warning.png'),('encounter/live-repel.png','live-repel.png'),('stage/film/0048.png','grey-windup.png'),('stage/film/0079.png','black-strike.png')]:shutil.copyfile(src/source,out/name)
subprocess.run(['ffmpeg','-loglevel','error','-y','-framerate','15','-i',str(src/'stage/film/%04d.png'),'-c:v','libx264','-pix_fmt','yuv420p','-crf','16','-movflags','+faststart',str(out/'two-shades.mp4')],check=True)
print(f'{len(files)} unretouched staged frames, 15 fps; observed peak {peak} particles; maximum grades:',[max(float(r[c+'_grade']) for r in rows) for c in ['silver','soot']]);print('Live encounter:',(src/'encounter/result.txt').read_text())
