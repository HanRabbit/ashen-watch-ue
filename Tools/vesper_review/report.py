"""Python + Pillow + ffmpeg. Compare original captures, never alter their exposure."""
import csv,json,shutil,subprocess,sys
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont,ImageStat
runs,out,report=map(Path,sys.argv[1:4]);out.mkdir(exist_ok=True,parents=True)
names=['court','home','nave','votive'];metrics={}
try: face=subprocess.check_output(['fc-match','-f','%{file}','PingFang SC'],text=True);zh='PingFang' in face
except (FileNotFoundError,subprocess.CalledProcessError): face='Arial.ttf';zh=False
labels=['庭院石路','门房 · 炉边','教堂 · 中殿','壁龛 · 蜡与灯芯'] if zh else ['COURTYARD','GATEHOUSE','NAVE','CANDLE / WAX']
for name in ['old-day','old-night','final-day','final-night','final-hands','final-live']:
 assert (runs/name/'result.txt').read_text().startswith('PASS '),name
# Contact sheets have labels in the margins only. Take distribution statistics on the original frames.
for when in ['night','day']:
 before,after=runs/('old-'+when),runs/('final-'+when); assert (before/'views.csv').read_bytes()==(after/'views.csv').read_bytes();assert (before/'renderer.txt').read_bytes()==(after/'renderer.txt').read_bytes()
 phases=list(csv.DictReader((after/'view-streaming.csv').open()))[-4:]; assert len(phases)==4
 assert all(int(r['day_phase'])==3 for r in phases) if when=='night' else all(int(r['day_phase']) in (0,1) for r in phases)
 # Readable on a desktop or a phone: left to right is always old -> new.
 sheet=Image.new('RGB',(990,1200),(16,19,23));draw=ImageDraw.Draw(sheet);font=ImageFont.truetype(face,17);small=ImageFont.truetype(face,14)
 draw.text((10,7),'上一版  /  灰影悬浮版' if zh else 'GREY SUSPENSION   /   BEFORE',font=font,fill='#afb5bd');draw.text((501,7),'当前版  /  烛夜' if zh else 'VESPER   /   AFTER',font=font,fill='#e2c79c');metrics[when]={}
 for row,(name,label) in enumerate(zip(names,labels)):
  y=40+row*288; draw.text((10,y),label,font=small,fill='#d6c6a8'); metrics[when][name]={}
  for x,(tag,folder) in enumerate([('old',before),('new',after)]):
   im=Image.open(folder/(name+'.png')).convert('RGB');assert im.size==(1280,720); l=im.convert('L');h=l.histogram();d=sum(h);metrics[when][name][tag]={'luma_mean':round(ImageStat.Stat(l).mean[0],2),'luma_median':ImageStat.Stat(l).median[0],'pct_luma_0_to_5':round(sum(h[:6])*100/d,2),'pct_luma_245_to_255':round(sum(h[245:])*100/d,2)}
   sheet.paste(im.resize((476,268),Image.Resampling.LANCZOS),(10+491*x,y+19))
 sheet.save(out/(when+'-comparison.jpg'),quality=92,subsampling=0)
# The three goals must move in opposite directions in the same cook, not by editing stills.
n=metrics['night'];assert n['court']['new']['luma_mean']<.87*n['court']['old']['luma_mean']; assert all(n[r]['new']['luma_mean']>n[r]['old']['luma_mean']+5 for r in ['home','nave']);assert all(n[r]['new']['pct_luma_0_to_5']<n[r]['old']['pct_luma_0_to_5'] for r in ['home','nave'])
src=runs/'final-hands';frames=sorted((src/'film').glob('*.png'));rows=list(csv.DictReader((src/'poses.csv').open()));assert len(rows)==len(frames)==241 and all(p.stem==f'{i:04}' and int(rows[i]['frame'])==i for i,p in enumerate(frames));assert min(float(r[t]) for r in rows for t in ['grey_L_toe_cm','grey_R_toe_cm'])>22
assert {0,2,4,5,6,7}==set(int(r['grey_mode']) for r in rows);assert 'PASS natural dusk-to-night' in (runs/'final-live/result.txt').read_text()
for mode in ['hands','day','night','live']:
 assert (src/'archive-identity.json').read_bytes()==(runs/f'final-{mode}'/'archive-identity.json').read_bytes(),mode
subprocess.run(['ffmpeg','-hide_banner','-loglevel','error','-y','-framerate','30','-i',str(src/'film/%04d.png'),'-c:v','libx264','-crf','16','-pix_fmt','yuv420p','-movflags','+faststart',str(out/'grey-hand-performance.mp4')],check=True)
for name,path in [('live-repel.png',runs/'final-live/live-repel.png'),('hearth-night.png',runs/'final-night/home.png'),('nave-night.png',runs/'final-night/nave.png'),('poses.csv',src/'poses.csv')]:shutil.copyfile(path,out/name)
a=json.loads(report.read_text(encoding='utf-8-sig'));assert a['failed']==a['notRun']==0 and len(a['tests'])>=79 and all(t['state']=='Success' for t in a['tests']);(out/'measurements.json').write_text(json.dumps({'note':'sRGB screenshot code values, Rec.601 luma; not physical lux','views':metrics,'capture_frames':len(frames),'automation':{k:a[k] for k in ['succeeded','succeededWithWarnings','failed','notRun']},'normal_encounter':(runs/'final-live/result.txt').read_text().strip()},indent=2)+'\n')
print(json.dumps(n,indent=2))
