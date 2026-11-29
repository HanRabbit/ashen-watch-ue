"""Validate the recording bank, plus (optionally) the actual audio-enabled packaged routes."""
import argparse
import hashlib
import json
import re
from pathlib import Path
import wave
import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]

def pcm(path):
    with wave.open(str(path),'rb') as w:
        assert w.getsampwidth() == 2 and w.getframerate() == 48000, path
        return np.frombuffer(w.readframes(w.getnframes()), '<i2').reshape(-1,w.getnchannels()).astype(float)/32768


def validate_bank():
    bank = json.loads((HERE/'edits.json').read_text()); edits = bank['edits']; masters = json.loads((HERE/'masters.json').read_text()); records = bank['recordings']
    bindings = re.findall(r'AddCue\((?:Sfx|Loop)Cues, TEXT\("([^"]+)"\), TEXT\("([^"]+)"\)\)', (ROOT/'Source/AshenWatch/Private/AshAtmosphereAudioComponent.cpp').read_text())
    assert len(set(k for k,_ in bindings)) == len(edits) == len(bindings)
    assert set(v for _,v in bindings) == masters.keys() == edits.keys()
    assert {str(e['source_id']) for e in edits.values()} == records.keys()
    notice = (ROOT/'Content/ThirdPartyNotices/Field-Recordings.txt').read_text()
    for v in records.values():
        assert v['license']=='CC0-1.0' and len(v['download_sha256']) == 64 and v['recording_evidence']
        assert all(v[k] in notice for k in ('author','source','title'))
    for name, info in masters.items():
        f = HERE.parent/'ash_atmosphere/generated/Audio'/(name+'.wav'); x = pcm(f)
        assert hashlib.sha256(f.read_bytes()).hexdigest() == info['sha256'] and x.shape==(info['frames'],info['channels']), name
        assert (ROOT/'Content/ThreePlayable/Atmosphere/Audio'/(name+'.uasset')).exists(), name
        assert .018 < np.abs(x).max() < .94 and np.sqrt(np.mean(x**2)) > .002, name
        if name.startswith('AMB_'):
            assert np.max(np.abs(x[0]-x[-1])) < .035, f'loop seam: {name}'
        else:
            assert np.abs(x[0]).max() < .001 and np.abs(x[-1]).max() < .001, f'edge pop: {name}'
    print(f"{len(records)} source recordings, {len(edits)} checked SoundWave masters")


def validate_run(root, name, expected):
    folder = root/name
    assert (folder/'result.txt').read_text().startswith('PASS '), name
    log = (folder/'game.log').read_text(errors='replace'); cues = re.findall(r'AshFieldTake: ([\w-]+)', log)
    assert all(any(c.startswith(prefix) for c in cues) for prefix in expected), (name,cues)
    previous = {}
    for c in cues:
        if c.startswith(('footstep-', 'run-')):
            bank, take = c.rsplit('-',1); assert previous.get(bank)!=take, c; previous[bank]=take
    samples = pcm(folder/'game-mix.wav'); assert samples.shape[1]==2 and len(samples)>48000*2
    peak = np.abs(samples).max(); rms = np.sqrt(np.mean(samples**2)); assert .018 < peak < .99 and rms>.002,(name,peak,rms)
    return dict(seconds=round(len(samples)/48000,2), peak_dbfs=round(20*np.log10(peak),1),rms_dbfs=round(20*np.log10(rms),1),takes=cues)

if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__); ap.add_argument('reviews',type=Path,nargs='?'); args=ap.parse_args(); validate_bank()
    if args.reviews:
        routes={'walk':['footstep-wood','footstep-stone','run-stone','cloth-','door'], 'grey':['greyAlert','greyWindup','lantern-raise','recoil'], 'wraith':['wraithAlert','wraithWindup','wraithStrike','hurt']}
        receipts = {(args.reviews/k/'archive-identity.json').read_bytes() for k in routes}; assert len(receipts)==1
        report = {k:validate_run(args.reviews,k,v) for k,v in routes.items()}
        print(json.dumps(report,indent=2)); (args.reviews/'mix-report.json').write_text(json.dumps(report,indent=2)+'\n')
