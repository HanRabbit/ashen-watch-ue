"""Make same-view review plates and verify that the observed geometry and on-foot run use the same cook."""

import argparse, json, re, sys
from pathlib import Path
import numpy as np
from PIL import Image
from verify_geometry import ROOT, check

sys.path[:0] = [
    str(ROOT / "Tools/cinematic_review"),
    str(ROOT / "Tools/interior_review"),
]
from check_package import inspect_log

# Import the typography helper by path; this module and the earlier report share a basename.
import importlib.util

spec = importlib.util.spec_from_file_location(
    "plates", ROOT / "Tools/interior_review/report.py"
)
plates = importlib.util.module_from_spec(spec)
spec.loader.exec_module(plates)


def read(p):
    return json.loads(p.read_text(encoding="utf-8-sig"))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("run", type=Path)
    p.add_argument("out", type=Path)
    a = p.parse_args()
    r = a.run.resolve()
    out = a.out
    out.mkdir(parents=True, exist_ok=True)
    pair = [r / "before", r / "after"]
    before, after = pair
    assert all(
        (before / n).read_bytes() == (after / n).read_bytes()
        for n in ("views.csv", "renderer.txt")
    )
    assert all((d / "result.txt").read_text().startswith("PASS") for d in pair)
    shots = [
        s
        for s in (after / "views.csv").read_text().splitlines()
        if s and not s.startswith("#")
    ]
    assert all((d / (s.split(",")[0] + ".png")).is_file() for s in shots for d in pair)
    geometry = check()
    meta = read(ROOT / "Saved/SurfaceDepth/mesh.json")
    imported = read(ROOT / "Saved/SurfaceDepth/import.json")
    identity = read(after / "archive-identity.json")
    route = (
        Path(
            re.search(
                r"^Packaged Metal smoke report: (.+)$",
                (r / "smoke.log").read_text(),
                re.M,
            )[1]
        )
        / "route"
    )
    assert identity == read(route / "archive-identity.json") and (
        route / "result.txt"
    ).read_text().startswith("PASS opened chapel door")
    logs = {}
    mark = f"ASH_ARCHITECTURE_RELIEF render_lod0={imported['lod0']} visual_collision=0 original_mesh=architecture macro_bounce=1"
    for name, d in [("gallery", after), ("walk", route)]:
        log = (d / "game.log").read_text(errors="replace")
        assert mark in log
        logs[name] = inspect_log(log, require_warden=True)
    test = Path(
        re.search(
            r"^\d+ tests passed: (.+/index.json)$", (r / "tests.log").read_text(), re.M
        )[1]
    )
    tests = read(test)["tests"]
    assert tests and all(t["state"] == "Success" for t in tests)
    lamp = Path((r / "lantern.log").read_text().splitlines()[0].split(": ", 1)[1])
    checks = read(lamp / "lantern_analysis.json")["checks"]
    assert len(checks) == 21 and all(c["ok"] for c in checks)

    def files(s):
        return [d / (s + ".png") for d in pair]

    plates.sheet(
        out / "relief.jpg",
        "Surface depth  /  Packaged Metal",
        [
            (
                "Gatehouse flags  /  Low view across the worn joint",
                files("flag-rake"),
                (332, 305, 1208, 720),
                277,
            ),
            (
                "Choir masonry  /  Grazing candlelight at the edge of a course",
                files("choir-rake"),
                (450, 107, 1245, 567),
                338,
            ),
        ],
    )
    plates.sheet(
        out / "play-camera.jpg",
        "Surface depth  /  In context",
        [
            (
                "New game  /  Same floor UVs, threshold and rug",
                files("spawn-flags"),
                None,
                329,
            ),
            (
                "The mended coat  /  Tension follows the cut rather than a repeated ripple",
                files("warden-back"),
                (345, 167, 910, 591),
                438,
            ),
        ],
    )
    roi = (70, 124, 320, 391)
    l = []
    for d in pair:
        im = np.asarray(Image.open(d / "choir-rake.png").convert("RGB").crop(roi))
        l.append(round(float(np.median(im @ np.array([0.2126, 0.7152, 0.0722]))), 2))
    assert abs(l[0] - l[1]) < 3, ("dark-side bounce changed", l)
    evidence = dict(
        run=str(r.relative_to(ROOT)),
        cameras=shots,
        archive_identities=[read(before / "archive-identity.json"), identity],
        renderer=(after / "renderer.txt").read_text().splitlines(),
        mesh=geometry,
        mesh_import=imported,
        fields=meta["scan_checks"],
        panels=meta["rectangles"],
        mounted=mark,
        packed_checks=logs,
        route=(route / "result.txt").read_text(),
        route_dir=str(route.relative_to(ROOT)),
        tests_passed=len(tests),
        test_report=str(test.relative_to(ROOT)),
        lantern_checks_passed=len(checks),
        lantern_fixture=str(lamp.relative_to(ROOT)),
        bounce_check=dict(
            shot="choir-rake", box=roi, before_after_display_luma_median=l
        ),
        note="Photographs are equal crops without grading. Distances in the geometry checks describe the authored mesh, not a luminance-derived depth estimate.",
    )
    (out / "run.json").write_text(json.dumps(evidence, indent=2) + "\n")
    print(mark, l, len(tests), len(checks))


if __name__ == "__main__":
    main()
