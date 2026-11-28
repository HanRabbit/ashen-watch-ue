#!/usr/bin/env python3
"""Build a small auditable record from an actual cooked release, not cvar intent."""
import argparse,hashlib,json,csv,re,configparser
from pathlib import Path
from study_report import timed, pairs
from archive_identity import identity
from check_package import inspect_log

def sha(p):
 h=hashlib.sha256()
 with p.open('rb') as f:
  for block in iter(lambda:f.read(8*1024**2),b''):h.update(block)
 return h.hexdigest()
def main():
 a=argparse.ArgumentParser();
 for n in ('run','baseline_project','project','suite','gpu_suite','out'):a.add_argument(n,type=Path)
 a.add_argument('--smoke',type=Path,required=True,help='independent archive smoke route directory'); a.add_argument('--lantern',type=Path,required=True,help='dedicated real-input PIE run')
 p=a.parse_args(); O=p.run; reports={}
 for key,loc in [('suite',p.suite),('gpu_suite',p.gpu_suite)]:
  data=json.loads((loc/'index.json').read_text(encoding='utf-8-sig'));assert data['tests'] and all(t['state']=='Success' for t in data['tests']);reports[key]={'tests':[t['fullTestPath'] for t in data['tests']],'index':str((loc/'index.json').resolve()),'sha256':sha(loc/'index.json')}
 archive=p.project/'Saved/FullMigration/Archive/Mac'; artifacts={s.name:sha(s) for s in [archive/'Play-ThreePlayable.command',archive/'AshenWatch.app/Contents/MacOS/AshenWatch',*sorted(archive.glob('**/Content/Paks/*.utoc')),*sorted(archive.glob('**/Content/Paks/*.ucas')),*sorted(archive.glob('**/Content/Paks/*.pak'))]};assert any(s.endswith('.ucas') for s in artifacts)
 stamp=identity(archive/'AshenWatch.app')
 for r in O.iterdir():
  if r.is_dir() and (r/'game.log').is_file(): assert json.loads((r/'archive-identity.json').read_text())==stamp, 'archive changed: '+r.name
 maps={};
 for name in ['Blockout','ThreeOriginal','ThreePlayable']:
  path=Path('Content/Maps')/(name+'.umap'); old=sha(p.baseline_project/path);new=sha(p.project/path);assert old==new, f'map changed: {name}';maps[name]=new
 rt={}
 for mode in ('on','off'):
  root=O/('candle-'+mode);flags=pairs(root/'raytracing.txt'); log=(root/'game.log').read_text(errors='replace');mount=inspect_log(log);lines=[line.split('RayTracedShadow (INLINE)',1)[1].split('┃')[0].strip() for line in log.splitlines() if 'RayTracedShadow (INLINE)' in line];assert bool(lines)==(mode=='on');assert flags['runtimeHWRT']==str(int(mode=='on')) and flags['lumenGlobalHardware']=='0' and flags['supportsInline']=='1' and flags['supportsRaygen']=='0';rt[mode]={'active_state':flags,'dispatches':lines,'log_sha256':sha(root/'game.log'),'streaming':list(csv.DictReader((root/'view-streaming.csv').open())),'check':mount}
 expected={f't-{tier}-{repeat}' for tier in ('720-cinema','1080-100','1080-83','1080-75') for repeat in ('a','b')}
 perf={s.name:timed(s) for s in sorted(O.glob('t-*'))}; assert set(perf)==expected
 def pref(folder):
  c=configparser.ConfigParser(); c.read(folder/'profile/preferences.ini',encoding='utf-8-sig'); return c.getint('AshenWatch.User','SceneSampling')
 sampling=O/'sampling-menu'; assert pref(sampling)==2 and (sampling/'sampling-menu.png').is_file() and '83% and resumed' in (sampling/'result.txt').read_text()
 for name,v in perf.items():
  v['log_qa']=inspect_log((O/name/'game.log').read_text(errors='replace'))
  root=O/name; percent=100 if name.startswith('t-720-') else int(name.split('-')[2]); assert pref(root)=={100:1,83:2,75:3}[percent]
  assert not list(root.glob('*.png')) and (root/'result.txt').read_text().strip()=='PASS opened chapel door and crossed threshold on foot'
  for k,want in {'GI':'1','reflections':'1','LumenGIAllow':'1','LumenReflectionsAllow':'1','VolumetricFog':'1','AAQuality':'3','AntiAliasingMethod':'4','VSync':'0'}.items(): assert v['settings'][k]==want,(name,k)
  v['frames_csv_sha256']=sha(root/'frames.csv');v['preferences_sha256']=sha(root/'profile/preferences.ini');v['wall_clock_sampling']='six real-time legs; no screenshots; isolated menu profile with explicit internal scale'
  assert v['active_rt']['runtimeHWRT']=='1' and v['settings']['ShadowQuality']=='3';assert float(v['settings']['ScreenPercentage'])==float(100 if name.startswith('t-720-') else name.split('-')[2]); assert v['settings']['viewport']==('1280x720' if name.startswith('t-720-') else '1920x1080')
 runs={};
 for key in ('gallery','extra','match-software','player-film','stairs','fir-current','fir-legacy','sampling-menu'):
  r=O/key;log=(r/'game.log').read_text(errors='replace'); assert (r/'result.txt').read_text().startswith('PASS ');runs[key]={'qa':inspect_log(log,assets=key!='fir-legacy'),'path':str(r.resolve()),'log_sha256':sha(r/'game.log'),'result':(r/'result.txt').read_text().strip()}
 smoke=p.smoke; assert json.loads((smoke/'archive-identity.json').read_text())==stamp and (smoke/'result.txt').read_text().startswith('PASS opened chapel door')
 runs['independent_smoke']={'path':str(smoke.resolve()),'log_sha256':sha(smoke/'game.log'),'qa':inspect_log((smoke/'game.log').read_text(errors='replace'))}
 d=p.out.parent; l=p.lantern; lan=json.loads((d/'lantern.json').read_text()); assert (d/'lantern.json').read_bytes()==(l/'lantern_analysis.json').read_bytes() and (d/'lantern.csv').read_bytes()==(l/'lantern_review.csv').read_bytes()
 assert all(c['ok'] for c in lan['checks']) and lan['wrist_bend']['status']=='available' and lan['stages']['walk_raised']['raw_last_rmb_down']==1
 motion=json.loads((d/'aw-motion-final14-report.json').read_text()); assert motion['automation']['failed_checks']==0 and sha(p.project/'Source/AshenWatch/Private/AshCharactersGait.cpp')==motion['source_change']['sha256']
 film=json.loads((d/'player-route.json').read_text()); assert Path(film['input_dir']).resolve()==(O/'player-film').resolve() and sha(d/'player-route.mp4')==film['mp4_sha256']
 reports['motion']={'run':motion['source_replay'],'automation':motion['automation'],'report_sha256':sha(d/'aw-motion-final14-report.json')}
 reports['lantern']={'run':str(l.resolve()),'checks':len(lan['checks']),'csv_sha256':sha(d/'lantern.csv'),'analysis_sha256':sha(d/'lantern.json')}
 media={n:sha(d/n) for n in ('aw-motion-final14-ab.mp4','player-route.mp4','player-route.jpg','conifers.jpg','choir-rays.jpg','horizon.jpg','lantern.jpg','rampart-camera.jpg','release-stills.jpg','release-stills.json','sampling-menu.png')}
 p.out.write_text(json.dumps({'media_sha256':media,'archive_files':artifacts,'capture_time_identity':stamp,'map_sha256_unchanged':maps,'reports':reports,'packaged_runs':runs,'per_light_raytracing':rt,'benchmark':perf},indent=2)+'\n')
if __name__=='__main__':main()
