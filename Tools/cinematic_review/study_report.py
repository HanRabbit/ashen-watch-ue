#!/usr/bin/env python3
"""Archive the diagnostics from rejected Metal paths, independently of the delivered profile."""
import argparse,csv,hashlib,json,statistics,re
from pathlib import Path
from make_report import timings

def text(p): return p.read_text(errors='replace')
def pairs(p): return dict(row.split('=',1) for row in text(p).splitlines())
def timed(p):
    assert text(p/'result.txt').startswith('PASS opened chapel door')
    rows=list(csv.DictReader((p/'frames.csv').open())); assert set(int(row['leg']) for row in rows)==set(range(6))
    return {'raw':str(p),'frame_time_wall':timings([float(row['wall_ms']) for row in rows]),'active_rt':pairs(p/'raytracing.txt'),'settings':pairs(p/'renderer.txt')}
def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('hw_trial','residency','launch','out'): ap.add_argument(name,type=Path)
    a=ap.parse_args();r={}
    r['rejected_hardware_lumen']={k:timed(a.hw_trial/k) for k in ['on1','off1','off2','on2']};r['hardware_reflection_comp']=[s.strip() for s in text(a.hw_trial/'gpu-profile/game.log').splitlines() if 'ReflectionHardwareRayTracingCS' in s][:4]
    assert r['hardware_reflection_comp']
    r['streaming_geometry']={}
    for label in ['resident1','resident0']:
        p=a.residency/label;k='RayTracingGeometry/'; keys=['ReferencedSizeMB','TotalAlwaysResidentSizeMB','TotalResidentSizeMB']; data={name:[] for name in keys}
        for row in csv.DictReader((p/'geometry-residency.csv').open()):
            try: vals={name:float(row[k+name]) for name in keys}
            except (ValueError,TypeError):continue
            for name,v in vals.items():data[name].append(v)
        assert min(map(len,data.values()))==160
        r['streaming_geometry'][label]={'frames':160,'median_MiB':{key:statistics.median(v) for key,v in data.items()},'raw':str(p)}
    r['allocator_cold_launches']=[]
    for p in sorted(a.launch.glob('launch-ansi-*')):
        log=text(p/'game.log'); result=text(p/'result.txt').strip();assert 'Allocator: ANSI' in log and result.startswith('PASS') and 'Game engine shut down' in log
        r['allocator_cold_launches'].append({'result':result,'log_sha256':hashlib.sha256((p/'game.log').read_bytes()).hexdigest(),'raw':str(p)})
    assert len(r['allocator_cold_launches'])==8
    a.out.write_text(json.dumps(r,indent=2)+'\n');print(a.out)
if __name__=='__main__':main()
