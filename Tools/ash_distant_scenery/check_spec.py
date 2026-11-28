#!/usr/bin/env python3
"""Offline acceptance checks; never launches UE or writes game assets."""
from __future__ import annotations

import ast
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
UE = HERE.parents[1]
sys.path.insert(0, str(HERE))
import generate_firs


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def parse_python(path: Path):
    ast.parse(path.read_text(), filename=str(path))


def main():
    for name in ("generate_firs.py", "distant_materials.py", "import_assets.py"):
        parse_python(HERE / name)

    stats = generate_firs.prototype_stats()
    near = stats["SM_AshDistantFirNear"]
    far = stats["SM_AshDistantFirFar"]
    require(near["triangles"] >= 3 * 96, "Near spruce is not more complex than the original 96-tri fir")
    require(42 < far["triangles"] <= 70, "Far broken-edge LOD must retain the source crown without exceeding 70 triangles")
    require(near["branches"] >= 24, "Near spruce lost too many discrete branch clusters")
    require(far["branches"] >= 8, "Far spruce lost too many silhouette breaks")
    for value in (near, far):
        low, high = value["bounds"]
        require(abs(low[1] + 0.10) < 1e-6, "Root height changed")
        require(abs(high[1] - 1.0) < 1e-6, "Top height changed")

    materials = (HERE / "distant_materials.py").read_text()
    for token in ("AirColor", "NightAmount", "EyeAdaptationInverse", "ExposureStability"):
        require(token in materials, f"Material spec missing {token}")
    require("FromSRGB" not in materials and "pow(2.2" not in materials,
            "Runtime material must not gamma-correct scene-light values")

    importer = (HERE / "import_assets.py").read_text()
    for token in ("recursive=True", "DistantFirs/StaticMeshes", "rename_asset",
                  "DISTANT_SCENERY_GLB_REUSE"):
        require(token in importer, f"Importer missing flatten/reuse path: {token}")

    overlay = (UE / "Source/AshenWatch/Private/AshDistantSceneryOverlay.cpp").read_text()
    for token in ("GetCurrentSkyKey", "Sky.FogColor", "Sky.HorizonColor", "Sky.StarIntensity",
                  "PerInstanceSMCustomData", "GetInstanceTransform"):
        require(token in overlay, f"Overlay missing {token}")
    require("FromSRGB" not in overlay and "Pow(2.2" not in overlay,
            "Overlay must consume the already-linear atmosphere colours directly")

    print(f"NEAR triangles={near['triangles']} branches={near['branches']}")
    print(f"FAR  triangles={far['triangles']} branches={far['branches']}")
    print("IMPORT recursive GLB discovery + flat rename/reuse: OK")
    print("MATERIAL live-air + EyeAdaptationInverse + no scene-light gamma: OK")
    print("OVERLAY transform/RGB preservation + dynamic atmosphere: OK")


if __name__ == "__main__":
    main()
