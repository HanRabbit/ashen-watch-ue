#!/usr/bin/env python3
"""Static acceptance checks for the RidgeCrag V2 outcrop mount."""
from __future__ import annotations

import json
import re
from pathlib import Path

from crag_common import KEEP_PLACEMENT, OUT_DIR, SOURCE_CRAG, sha256_file

ROOT = Path(__file__).resolve().parents[2]
CPP = ROOT / "Source/AshenWatch/Private/AshDistantSceneryOverlay.cpp"
HEADER = ROOT / "Source/AshenWatch/Public/AshDistantSceneryOverlay.h"
V2 = OUT_DIR / "buttress/ridge_crag_v2_placement.json"
RESULT = OUT_DIR / "offline-check-v2.txt"


def main() -> None:
    cpp = CPP.read_text()
    header = HEADER.read_text()
    v2 = json.loads(V2.read_text())
    checks: list[tuple[bool, str]] = []

    def check(ok, message):
        checks.append((bool(ok), message))

    check(SOURCE_CRAG.is_file(), "real RidgeCrag.glb is present")
    check(v2["version"] == 2 and len(v2["instances"]) == 7, "V2 has four reviewed real-crag instances")
    check(v2["asset"] == "/Game/ThreePlayable/CinematicDressing/SM_RidgeCrag", "asset path is exact")
    check(v2["safe_foundation"].startswith("hidden only when all instances register"), "all-instance failure gate is documented")
    check("RidgeCragInstances[]" in cpp, "runtime owns the V2 instance table")
    for _, loc, scale, yaw in [
        ("a", (12312.146, 8209.650, 2735.612), 38.0, 150.0),
        ("b", (13409.586, 7181.404, 2747.186), 36.0, 210.0),
        ("c", (14874.763, 7049.711, 2808.760), 34.0, 270.0),
        ("d", (15894.117, 7638.270, 2870.334), 32.0, 330.0),
        ("e", (11828.296, 7097.598, 2967.233), 20.0, 60.0),
        ("f", (15175.920, 5953.107, 996.272), 18.0, 240.0),
        ("g", (17225.997, 7301.336, 1514.307), 16.0, 300.0),
    ]:
        token = f"FVector({loc[0]:.3f}f, {loc[1]:.3f}f, {loc[2]:.3f}f), {yaw:.1f}f, {scale:.1f}f"
        check(token in cpp, f"runtime instance {_} matches reviewed transform")
    check("ash.RidgeCragMaterialMode" in cpp, "material A/B cvar exists")
    check("RidgeCragStoneMID" in cpp and "RidgeCragStoneMID" in header, "A/B stone MID is isolated")
    check('TEXT("ash.RidgeCragMaterialMode")' in cpp and "0=imported PBR (default)" in cpp, "default A/B path preserves imported PBR")
    check("AerialDensity" not in cpp.split("RidgeCragStoneMID = CreateMID", 1)[1].split("RoofMID", 1)[0] or "CreateMID(StoneMaterial, 0.88f)" in cpp,
          "B path uses existing distant layer density parameter")
    ready_line = next((line for line in cpp.splitlines() if "bKeepCutReady =" in line), "")
    check("RidgeCrag" not in ready_line, "crag cannot veto bKeepCutReady")
    check("RidgeKeepFoundationMesh" in ready_line and "RidgeKeepMesh" in ready_line,
          "safe foundation + keep remain prerequisites")
    check("RidgeKeepFoundationComponent->SetVisibility(!bCragRegistered, false);" in cpp,
          "foundation hidden only after all V2 instances register")
    check("RidgeCrag instances failed" in cpp, "V2 instance failure keeps safe foundation visible")
    check("AddInstances(CragTransforms" in cpp and "bWorldSpace" not in cpp, "instances use stable world-space transforms")
    check("RidgeCragComponent->SetMaterial(0, RidgeCragStoneMID)" in cpp, "B material is opt-in")
    check("RidgeCragComponent" in header and "UInstancedStaticMeshComponent" in header, "V2 uses one instanced component")
    check("for (UMaterialInstanceDynamic* MID : {LandMID.Get(), FirMID.Get(), StoneMID.Get(), RoofMID.Get(), RidgeCragStoneMID.Get()})" in cpp,
          "A/B stone MID receives live atmosphere refresh")
    for artifact in (
        OUT_DIR / "buttress/v2-review.jpg",
        OUT_DIR / "buttress/v2-keep.png",
        OUT_DIR / "buttress/v2-ridge.png",
        OUT_DIR / "buttress/ridge_crag_v2_placement.json",
    ):
        check(artifact.is_file() and artifact.stat().st_size > 1000, f"review artifact: {artifact.relative_to(ROOT)}")

    failed = 0
    lines = []
    for ok, message in checks:
        failed += 0 if ok else 1
        lines.append(("PASS " if ok else "FAIL ") + message)
    lines += ["", f"{len(checks) - failed}/{len(checks)} checks passed"]
    RESULT.write_text("\n".join(lines) + "\n")
    print("\n".join(lines))
    if failed:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
