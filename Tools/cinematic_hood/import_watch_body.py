#!/usr/bin/env python3
"""Import the offline masked Hunter body into the cinematic dressing package.

Run once, outside the play map:
  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript \
    -script=Tools/cinematic_hood/import_watch_body.py -unattended -NullRHI

The source is Tools/cinematic_hood/generated/WatchmanHoodBody.glb. It is an
index-only copy of the real Hunter mesh with the tall hat and hair cards removed;
JOINTS_0, WEIGHTS_0, inverse bind matrices and the source animation are retained.
"""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path

import unreal as ue

ROOT = Path(ue.Paths.project_dir()).resolve()
SOURCE = ROOT / "Tools/cinematic_hood/generated/WatchmanHoodBody.glb"
STAGING = "/Game/ThreePlayable/CinematicDressing/Source/WatchmanHoodBody"
TARGET = "/Game/ThreePlayable/CinematicDressing/SM_WatchmanHoodBody"
HUNTER = "/Game/ThreePlayable/Characters/Hunter/hunter/SkeletalMeshes/hunter.hunter"
HUNTER_SKELETON = "/Game/ThreePlayable/Characters/Hunter/hunter/SkeletalMeshes/hunter_Skeleton"
REPORT = ROOT / "Tools/cinematic_hood/body_import_report.json"
VERIFY_ONLY = os.environ.get("AW_HOOD_BODY_VERIFY_ONLY") == "1"
ASSET = ue.EditorAssetLibrary


def digest(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def main() -> None:
    if not SOURCE.is_file():
        raise RuntimeError(f"Missing body source: {SOURCE}")
    source_sha = digest(SOURCE)
    hunter = ue.load_asset(HUNTER)
    hunter_skeleton = ue.load_asset(HUNTER_SKELETON)
    if not isinstance(hunter, ue.SkeletalMesh) or not isinstance(hunter_skeleton, ue.Skeleton):
        raise RuntimeError("Hunter/skeleton asset lookup failed")

    imported_paths = []
    if VERIFY_ONLY:
        mesh = ue.load_asset(TARGET)
        if not isinstance(mesh, ue.SkeletalMesh):
            raise RuntimeError(f"Verify-only target is missing: {TARGET}")
        imported_paths = [mesh.get_path_name()]
    else:
        # The import is always staged, then promoted only after the one-mesh/one-skin
        # contract is checked. Re-running replaces the promoted asset, never the map.
        task = ue.AssetImportTask()
        task.filename = str(SOURCE)
        task.destination_path = STAGING
        task.automated = True
        task.replace_existing = True
        task.save = True
        ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        if not task.imported_object_paths:
            raise RuntimeError("GLB importer returned no objects")
        imported_paths = [str(path) for path in task.imported_object_paths]

        imported = []
        for path in imported_paths:
            asset = ue.load_asset(path)
            if asset:
                imported.append(asset)
        meshes = [a for a in imported if isinstance(a, ue.SkeletalMesh)]
        if len(meshes) != 1:
            raise RuntimeError(f"Expected one skeletal mesh, got {len(meshes)}")
        mesh = meshes[0]
        print("ASH_HOOD_BODY_IMPORTED", mesh.get_path_name(), flush=True)

    # Prefer reusing the canonical Hunter skeleton. Some glTF importer versions
    # expose Skeleton as read-only; fall back to adding reciprocal compatibility
    # and leave the exact imported skeleton reference intact.
    reused = False
    try:
        mesh.set_editor_property("skeleton", hunter_skeleton)
        reused = mesh.skeleton == hunter_skeleton
        print("ASH_HOOD_BODY_SET_SKELETON", reused, flush=True)
    except Exception as exc:
        print("ASH_HOOD_BODY_SET_SKELETON_EXCEPTION", repr(exc), flush=True)
    mesh_skeleton = mesh.skeleton
    if not isinstance(mesh_skeleton, ue.Skeleton):
        raise RuntimeError("Imported skeletal mesh has no skeleton")

    if not reused and not VERIFY_ONLY:
        if hunter_skeleton not in list(mesh_skeleton.compatible_skeletons):
            hunter_skeleton.add_compatible_skeleton(mesh_skeleton)
        if mesh_skeleton not in list(hunter_skeleton.compatible_skeletons):
            mesh_skeleton.add_compatible_skeleton(hunter_skeleton)
        ASSET.save_loaded_asset(hunter_skeleton, False)
        ASSET.save_loaded_asset(mesh_skeleton, False)

    if not VERIFY_ONLY:
        if ASSET.does_asset_exist(TARGET):
            if not ASSET.delete_asset(TARGET):
                raise RuntimeError(f"Cannot replace {TARGET}")
        if mesh.get_path_name() != TARGET + "." + TARGET.rsplit("/", 1)[-1]:
            if not ASSET.rename_asset(mesh.get_path_name(), TARGET):
                raise RuntimeError(f"Cannot promote {mesh.get_path_name()} -> {TARGET}")
    mesh = ue.load_asset(TARGET)
    if not isinstance(mesh, ue.SkeletalMesh):
        raise RuntimeError(f"Promoted asset is not a skeletal mesh: {TARGET}")
    if not VERIFY_ONLY and not ASSET.save_loaded_asset(mesh, False):
        raise RuntimeError(f"Cannot save {TARGET}")

    mesh_skeleton = mesh.skeleton
    if not isinstance(mesh_skeleton, ue.Skeleton):
        raise RuntimeError("Promoted skeletal mesh has no skeleton")
    compatible = mesh_skeleton == hunter_skeleton or mesh_skeleton in list(hunter_skeleton.compatible_skeletons)
    uasset = Path(ue.Paths.project_content_dir()) / "ThreePlayable/CinematicDressing/SM_WatchmanHoodBody.uasset"
    if not uasset.is_file():
        raise RuntimeError(f"Missing imported uasset: {uasset}")
    report = {
        "schema": 1,
        "marker": "ASH_HOOD_BODY_OK",
        "verifyOnly": VERIFY_ONLY,
        "source": str(SOURCE),
        "sourceSha256": source_sha,
        "importedObjectPaths": imported_paths,
        "asset": TARGET,
        "uasset": str(uasset),
        "uassetBytes": uasset.stat().st_size,
        "uassetSha256": digest(uasset),
        "skeleton": mesh_skeleton.get_path_name(),
        "hunterSkeleton": hunter_skeleton.get_path_name(),
        "reusedHunterSkeleton": bool(mesh_skeleton == hunter_skeleton),
        "skeletonCompatible": bool(compatible),
        "materials": [m.get_path_name() for m in mesh.materials],
    }
    REPORT.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print("ASH_HOOD_BODY_OK " + json.dumps(report), flush=True)


if __name__ == "__main__":
    main()
