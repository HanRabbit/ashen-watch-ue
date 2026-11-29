"""Re-cut licensed performances, never generate sound. Requires numpy, ffmpeg, curl.

python3 Tools/field_audio/master.py /path/to/cache [--fetch]
The source digest is the exact Freesound HQ rendition, not the original mic WAV.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import wave

import numpy as np

HERE = Path(__file__).resolve().parent
OUT = HERE.parent / 'ash_atmosphere/generated/Audio'
RATE = 48000


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('cache', type=Path)
    ap.add_argument('--fetch', action='store_true')
    args = ap.parse_args()
    args.cache.mkdir(parents=True, exist_ok=True)
    bank = json.loads((HERE / 'edits.json').read_text())
    masters = {}
    OUT.mkdir(parents=True, exist_ok=True)
    for id, source in bank['recordings'].items():
        path = args.cache / (id + '.mp3')
        if args.fetch and (not path.exists() or sha(path) != source['download_sha256']):
            temp = path.with_suffix('.part')
            subprocess.run(['curl','-fL','--retry','3',source['download'], '-o',temp], check=True)
            if sha(temp) != source['download_sha256']:
                raise ValueError('Changed source rendition: ' + id)
            temp.replace(path)
        if sha(path) != source['download_sha256']:
            raise ValueError('Incorrect input: ' + str(path))
    for name, e in sorted(bank['edits'].items()):
        ch = e['channels']; path = args.cache / (str(e['source_id']) + '.mp3')
        audio = subprocess.check_output(['ffmpeg','-nostdin','-v','error','-i',path,
            '-ss',str(e['in_s']),'-t',str(e['out_s'] - e['in_s']),'-af',
            f"highpass=f={e['hp_hz']},lowpass=f={e['lp_hz']}", '-ar',str(RATE),'-ac',str(ch),'-f','f32le','-'])
        x = np.frombuffer(audio, dtype='<f4').reshape(-1, ch).copy()
        if abs(len(x)/RATE - (e['out_s'] - e['in_s'])) > .025:
            raise ValueError('Bad cut length: ' + name)
        x -= x.mean(axis=0)
        n = round(e.get('overlap_s', 0)*RATE)
        if n:
            # Rotate the overlap to the end. Tail joins head; head[n-1] meets head[n]
            # across the playback boundary, keeping both level and slope continuous.
            r = np.linspace(0, 1, n, dtype='f4')[:,None]
            x = np.concatenate([x[n:-n], x[-n:]*(1-r) + x[:n]*r])
        else:
            n = round(.004*RATE); x[:n] *= np.linspace(0,1,n)[:,None]
            n = round(e['tail_s']*RATE); x[-n:] *= np.linspace(1,0,n)[:,None]
        peak = np.abs(x).max(); rms = np.sqrt(np.mean(x*x))
        if peak < 1e-5 or rms < 1e-6: raise ValueError('Empty recording: ' + name)
        x *= min(10**(e['peak_db']/20)/peak, 10**(e['rms_ceiling_db']/20)/rms)
        out = OUT / (name + '.wav')
        with wave.open(str(out),'wb') as w:
            w.setparams((ch,2,RATE,0,'NONE','not compressed'))
            w.writeframes(np.rint(x*32767).astype('<i2').tobytes())
        masters[name] = {'sha256':sha(out),'frames':len(x),'channels':ch}
    (HERE/'masters.json').write_text(json.dumps(masters, indent=2)+'\n')

if __name__ == '__main__': main()
