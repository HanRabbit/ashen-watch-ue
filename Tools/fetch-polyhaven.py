#!/usr/bin/env python3
"""Download Poly Haven (CC0) PBR texture sets at 4k: diff, nor_gl, arm, disp."""
import json, sys, urllib.request, pathlib
UA = {"User-Agent": "ashen-watch-asset-fetch/1.0 (personal project)"}
def get(url, timeout): return urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=timeout)
out = pathlib.Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
for name in sys.argv[2:]:
    meta = json.load(get(f"https://api.polyhaven.com/files/{name}", 30))
    for key, slot in (("Diffuse", "diff"), ("nor_gl", "nor"), ("arm", "arm"), ("Displacement", "disp")):
        try:
            url = meta[key]["4k"]["jpg"]["url"]
        except KeyError:
            print("skip", name, key); continue
        dst = out / f"{name}_{slot}.jpg"
        if dst.exists() and dst.stat().st_size > 1000: continue
        for attempt in range(5):
            try:
                tmp = dst.with_suffix(".part")
                with get(url, 60) as r, open(tmp, "wb") as f:
                    while chunk := r.read(1 << 20): f.write(chunk)
                tmp.rename(dst); break
            except Exception as e:
                print("retry", dst.name, attempt, type(e).__name__)
        else:
            print("FAILED", dst.name)
        print("ok", dst.name, dst.stat().st_size // 1024, "KB")
