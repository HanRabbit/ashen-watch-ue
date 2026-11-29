#!/usr/bin/env python3
"""Summarise fixed gameplay views, not a synthetic GPU benchmark. Requires ImageMagick."""
import csv, json, re, statistics, subprocess, sys
from pathlib import Path
review, baseline, tests = map(Path, sys.argv[1:4]); views=['threshold','yard','rampart']
def label_luma(path):
    # The UE PNG alpha channel is not scene luminance. Fixed central crop in a 1280x720 capture.
    return float(subprocess.check_output(['magick',str(path),'-alpha','off','-crop','1000x550+140+85','+repage','-grayscale','Rec709Luma','-format','%[fx:median]','info:']))
def gpu(folder):
    with (review/folder/'frames.csv').open() as f: rows=list(csv.DictReader(f))
    return {name:round(statistics.median(float(row['gpu_ms']) for row in rows if int(row['leg'])==i),3) for i,name in enumerate(views,1)}
def rms(a,b):
    p=subprocess.run(['magick','compare','-alpha','off','-metric','RMSE',str(a),str(b),'null:'],capture_output=True,text=True)
    if p.returncode not in (0,1): raise ValueError(p.stderr)
    return float(re.search(r'\(([^)]+)\)',p.stderr).group(1))
r=json.loads(tests.read_text(encoding='utf-8-sig')); assert all(t['state']=='Success' for t in r['tests'])
result={'engine_automation_passed':len(r['tests']), 'report':str(tests),'route':(review/'route/result.txt').read_text(encoding='utf-8-sig').strip(),
        'stairs':(review/'stairs/result.txt').read_text(encoding='utf-8-sig').strip(), 'bell': re.findall(r'ASH_PEAL_SWEEP[^\n]+',(review/'route/game.log').read_text(errors='replace'))[-1],
        'display_luma_median_old_new':{n:[label_luma(d/(n+'.png')) for d in [baseline,review/'night']] for n in ['nave','votive']},
        'median_gpu_ms_by_view':{v:gpu(v) for v in ['air-default','air-off','night-low-default','night-low-off']},
        'dust_on_off_frame_rms':{name:{v:rms(review/on/(v+'.png'),review/off/(v+'.png')) for v in views} for name,on,off in [('day','air-default','air-off'),('night_low','night-low-default','night-low-off')]},
        'notes':'1280x720, 100% sampling. GPU medians exclude camera cuts and screenshot frames. Short local samples; not an FPS guarantee. RMS includes temporal lighting variation.'}
print(json.dumps(result,ensure_ascii=False,indent=2))
