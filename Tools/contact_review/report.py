"""Write ungraded crops and verify the actual GPU passes, not just project settings."""

import argparse
import csv
import json
import re
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw


def settings(file):
    return dict(
        line.split("=", 1) for line in file.read_text().splitlines() if "=" in line
    )


def main(root, out):
    out.mkdir(parents=True, exist_ok=True)
    ref, film = root / "reference", root / "film"
    expected = (ref / "views.csv").read_bytes()
    summary = {
        "gallery": {},
        "routes": {},
        "scatter": json.loads((root / "scatter.json").read_text()),
    }
    for name in ["reference", "film", "profile-rt", "software", "high"]:
        d = root / name
        assert (d / "result.txt").read_text().startswith("PASS captured gallery")
        assert (d / "views.csv").read_bytes() == expected
        rows = list(csv.DictReader((d / "view-streaming.csv").open()))
        assert len(rows) == 7 and all(int(x["frames_since_cut"]) >= 48 for x in rows)
        for n in expected.decode().splitlines():
            if n and not n.startswith("#"):
                with Image.open(d / (n.split(",")[0] + ".png")) as im:
                    assert im.size == (1280, 720)
        rt = settings(d / "raytracing.txt")
        log = (d / "game.log").read_text(errors="replace")
        passes = re.findall(
            r"(ShortRangeAO_ScreenSpace[^┃\n]*?\)|RayTracedShadow \(INLINE\) \(spp=\d+\) \d+x\d+)",
            log,
        )
        hw_passes = {
            "reflection": "ReflectionHardwareRayTracingCS default",
            "direct_cache_update": "LumenDirectLightingHardwareRayTracingCS",
            "radiosity": "HardwareRayTracingCS <indirect>",
            "probe_gather": "LumenScreenProbeGatherHardwareRayTracingIndirectArgsCS",
        }
        dispatched = {
            k: any(v in line for line in log.splitlines() if "┃" in line)
            for k, v in hw_passes.items()
        }
        if name in ("profile-rt", "software", "high"):
            assert all(on == (name == "profile-rt") for on in dispatched.values()), (
                name,
                dispatched,
            )
            assert int(rt["runtimeHWRT"]) == (name == "profile-rt")
        if name != "reference":
            assert float(rt["normalBiasCm"]) == 0.65 and rt["HWRTAO"] == "0"
            assert rt["visibilityBitmask"] == "1" and rt["bentNormal"] == "1"
        if name in ("profile-rt", "software", "high"):
            want = (
                "Rays=2, Steps=3, DownsampleFactor:2"
                if name == "high"
                else "Rays=3, Steps=4, DownsampleFactor:1"
            )
            assert any("VisibilityBitmask" in v and want in v for v in passes)
        if name != "film":
            assert any("RayTracedShadow" in v for v in passes) == (name == "profile-rt")
        if name != "reference":
            assert (d / "archive-identity.json").read_bytes() == (
                film / "archive-identity.json"
            ).read_bytes()
        summary["gallery"][name] = {
            "runtimeHWRT": int(rt["runtimeHWRT"]),
            "gpu_passes": passes,
            "global_inline_passes_in_capture": dispatched
            if name in ("profile-rt", "software", "high")
            else None,
            "views": len(rows),
        }
    assert (ref / "archive-identity.json").read_bytes() != (
        film / "archive-identity.json"
    ).read_bytes()

    def image_luma(d, view):
        return np.asarray(Image.open(d / (view + ".png")).convert("L"), dtype=np.int16)

    # A triangle occluder at the quarry/flag junction is very visible at this fixed lens.
    roi = np.s_[553:607, 390:550]
    delta = (
        image_luma(film, "quarry")[roi] - image_luma(root / "software", "quarry")[roi]
    )
    summary["quarry_negative_outliers_percent"] = round(
        float((delta < -20).mean() * 100), 3
    )
    assert summary["quarry_negative_outliers_percent"] < 1.5
    for d in (ref, film, root / "software"):
        a = image_luma(d, "nave")
        summary["gallery"][d.name]["nave_display_luma_median"] = int(np.median(a))
        summary["gallery"][d.name]["nave_below_12_fraction"] = round(
            float((a < 12).mean()), 4
        )
    assert summary["gallery"]["film"]["nave_below_12_fraction"] < 0.40
    for name in ("run-old", "run-new"):
        d = root / name
        assert (d / "result.txt").read_text().startswith("PASS opened chapel door")
        match = ref if name == "run-old" else film
        assert (d / "archive-identity.json").read_bytes() == (
            match / "archive-identity.json"
        ).read_bytes()
        rows = list(csv.DictReader((d / "frames.csv").open()))
        summary["routes"][name] = {"frames": len(rows)}
        for k in ("gpu_ms", "wall_ms"):
            times = [float(r[k]) for r in rows if float(r[k]) > 0]
            summary["routes"][name][k + "_p50_p95_p99"] = [
                round(float(x), 2) for x in np.percentile(times, (50, 95, 99))
            ]
    # Make contact easier to inspect: identical crops from both PNGs, no exposure or contrast adjustment.
    crops = [
        ("litter", (494, 335, 1034, 575), "01  Root line and leaf contact"),
        ("bench", (463, 295, 1003, 535), "02  Feet of the cooper's bench"),
        ("quarry", (307, 418, 847, 658), "03  Window reveal / worn flagstones"),
    ]
    canvas = Image.new("RGB", (1112, 36 + len(crops) * 269), (26, 27, 27))
    draw = ImageDraw.Draw(canvas)
    for j, (d, title) in enumerate(
        [
            (ref, "BEFORE  /  previous Mac build"),
            (film, "AFTER  /  same lens, same morning"),
        ]
    ):
        x = 10 + j * 550
        draw.text((x, 11), title, fill="#ede8e1")
        for i, (name, box, cap) in enumerate(crops):
            y = 36 + i * 269
            canvas.paste(
                Image.open(d / (name + ".png")).convert("RGB").crop(box), (x, y)
            )
            draw.text((x, y + 246), cap, fill="#d9d6d2")
    canvas.save(out / "contacts.jpg", quality=95, subsampling=0)
    (out / "measurements.json").write_text(json.dumps(summary, indent=2) + "\n")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("run", type=Path)
    p.add_argument("out", type=Path)
    a = p.parse_args()
    main(a.run, a.out)
