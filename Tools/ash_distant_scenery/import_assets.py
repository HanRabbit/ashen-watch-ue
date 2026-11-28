"""Create /Game/ThreePlayable/DistantScenery assets without touching maps.

Run inside Unreal Editor (Python):
  UnrealEditor-Cmd AshenWatch.uproject \
    -run=pythonscript -script=Tools/ash_distant_scenery/import_assets.py

Readback only:
  AW_DISTANT_SCENERY_VERIFY=1 UnrealEditor-Cmd ... (same arguments)

Force regeneration:
  AW_DISTANT_SCENERY_REBUILD=1 UnrealEditor-Cmd ... (same arguments)

This script writes only:
  /Game/ThreePlayable/DistantScenery/StaticMeshes/SM_AshDistantFirNear
  /Game/ThreePlayable/DistantScenery/StaticMeshes/SM_AshDistantFirFar
  /Game/ThreePlayable/DistantScenery/Textures/T_AshDistantSceneryGrain
  /Game/ThreePlayable/DistantScenery/Materials/M_AshDistantScenery{LAND,FIR,STONE,ROOF}

It never loads or saves ThreePlayable, ThreeOriginal, sky, fog or lighting.
"""
from __future__ import annotations

import os
from pathlib import Path
import sys

import unreal as ue

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from generate_firs import default_output, prototype_stats, write_glb
from distant_materials import ensure_materials

ROOT = "/Game/ThreePlayable/DistantScenery"
STATIC_DEST = ROOT + "/StaticMeshes"
TEXTURE_DEST = ROOT + "/Textures"
TEXTURE_PATH = TEXTURE_DEST + "/T_AshDistantSceneryGrain"

PROJECT = Path(ue.Paths.project_dir()).resolve()
GLB = default_output()
GRAIN = PROJECT / "SourceArt/three/scenery/SceneryGrain.png"
VERIFY = os.environ.get("AW_DISTANT_SCENERY_VERIFY") == "1"
REBUILD = os.environ.get("AW_DISTANT_SCENERY_REBUILD") == "1"

ASSET = ue.EditorAssetLibrary
ASSET_TOOLS = ue.AssetToolsHelpers.get_asset_tools()


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def expected_meshes():
    return prototype_stats()


def mesh_names():
    return tuple(expected_meshes().keys())


def target_mesh_path(name: str) -> str:
    return f"{STATIC_DEST}/{name}"


def candidate_meshes(name: str):
    candidates = []
    if not ASSET.does_directory_exist(STATIC_DEST):
        return candidates
    paths = {str(p).split(".", 1)[0] for p in ASSET.list_assets(STATIC_DEST, recursive=True)}
    # The Interchange layout observed in /tmp/pres-import_assets.log. Keeping
    # this exact fallback also works before a stale Asset Registry refresh.
    paths.add(f"{STATIC_DEST}/DistantFirs/StaticMeshes/{name}")
    for path in sorted(paths):
        if path.rsplit("/", 1)[-1].split(".")[0] != name:
            continue
        if not ASSET.does_asset_exist(path):
            continue
        asset = ue.load_asset(path)
        if isinstance(asset, ue.StaticMesh):
            canonical = str(asset.get_path_name()).split(".", 1)[0]
            if canonical not in candidates:
                candidates.append(canonical)
    return candidates


def move_existing_to_flat(name: str):
    """Interchange writes GLB meshes under DistantFirs/StaticMeshes; flatten it."""
    target = target_mesh_path(name)
    if ASSET.does_asset_exist(target):
        return target
    candidates = candidate_meshes(name)
    if not candidates:
        return None
    require(len(candidates) == 1,
            f"Multiple pre-flatten mesh candidates for {name}: {candidates}")
    if not ASSET.does_directory_exist(STATIC_DEST):
        require(ASSET.make_directory(STATIC_DEST), f"Cannot create {STATIC_DEST}")
    current = candidates[0]
    require(ASSET.rename_asset(current, target),
            f"Cannot move {current} -> {target}")
    ue.log(f"DISTANT_SCENERY_MESH_FLATTEN {current} -> {target}")
    return target


def expected_ue_bounds(expected):
    low, high = expected["bounds"]
    return ((100 * low[0], 100 * low[2], 100 * low[1]),
            (100 * high[0], 100 * high[2], 100 * high[1]))


def mesh_matches_expected(mesh, expected):
    if not isinstance(mesh, ue.StaticMesh):
        return False
    if mesh.get_num_triangles(0) != expected["triangles"]:
        return False
    expected_min, expected_max = expected_ue_bounds(expected)
    box = mesh.get_bounding_box()
    actual_min = (box.min.x, box.min.y, box.min.z)
    actual_max = (box.max.x, box.max.y, box.max.z)
    return (max(abs(a - e) for a, e in zip(actual_min, expected_min)) < 1.0
            and max(abs(a - e) for a, e in zip(actual_max, expected_max)) < 1.0)


def targets_are_current():
    for name, expected in expected_meshes().items():
        path = target_mesh_path(name)
        if not ASSET.does_asset_exist(path):
            return False
        if not mesh_matches_expected(ue.load_asset(path), expected):
            return False
    return True


def remove_mesh_candidates():
    for name in mesh_names():
        for path in candidate_meshes(name):
            require(ASSET.delete_asset(path), f"Cannot replace {path}")


def import_glb():
    if VERIFY:
        # Readback may be run after source art has moved out of the working
        # tree; the imported assets are the verification target.
        return

    # A previous Interchange import may already have produced the right meshes
    # one folder deeper. Move those first so a retry reuses them instead of
    # importing a second copy.
    if not REBUILD:
        for name in mesh_names():
            move_existing_to_flat(name)
        if targets_are_current():
            ue.log("DISTANT_SCENERY_GLB_REUSE " + GLB.as_posix())
            return

    # Stale nested or flat packages both need to disappear before Interchange
    # runs, otherwise it creates a second copy under DistantFirs/StaticMeshes.
    remove_mesh_candidates()

    # Always regenerate the source GLB when a rebuild is required. This also
    # upgrades previous prototypes even when Interchange cached their source file.
    write_glb(GLB)
    task = ue.AssetImportTask()
    task.filename = str(GLB)
    task.destination_path = STATIC_DEST
    task.automated = True
    task.save = True
    task.replace_existing = True
    ASSET_TOOLS.import_asset_tasks([task])
    require(task.imported_object_paths, f"No assets imported from {GLB}")
    for name in mesh_names():
        require(move_existing_to_flat(name) is not None,
                f"Interchange did not produce mesh {name} below {STATIC_DEST}")
    ue.log(f"DISTANT_SCENERY_GLB_IMPORT {GLB}")


def ensure_meshes():
    stats = expected_meshes()
    meshes = {}
    for name, expected in stats.items():
        mesh = ue.load_asset(target_mesh_path(name))
        require(isinstance(mesh, ue.StaticMesh), f"Not a StaticMesh: {name}")
        settings = mesh.get_editor_property("nanite_settings").copy()
        if not VERIFY and settings.enabled:
            settings.enabled = False
            mesh.set_editor_property("nanite_settings", settings)
            require(ASSET.save_loaded_asset(mesh, False), f"Cannot save {name}")
        require(not mesh.get_editor_property("nanite_settings").enabled,
                f"Nanite is not expected for the low-poly fir LOD: {name}")
        require(mesh_matches_expected(mesh, expected),
                f"{name}: geometry does not match the generated LOD")
        meshes[name] = mesh
        ue.log(f"DISTANT_SCENERY_MESH_CHECK {name}: {expected['triangles']} triangles")
    return meshes


def ensure_grain():
    if not VERIFY and (REBUILD or not ASSET.does_asset_exist(TEXTURE_PATH)):
        require(GRAIN.is_file(), f"Missing source grain texture: {GRAIN}")
        task = ue.AssetImportTask()
        task.filename = str(GRAIN)
        task.destination_path = TEXTURE_DEST
        task.set_editor_property("destination_name", "T_AshDistantSceneryGrain")
        task.automated = True
        task.save = True
        task.replace_existing = True
        ASSET_TOOLS.import_asset_tasks([task])
        require(task.imported_object_paths, f"No texture imported from {GRAIN}")

    require(ASSET.does_asset_exist(TEXTURE_PATH), f"Missing texture: {TEXTURE_PATH}")
    texture = ue.load_asset(TEXTURE_PATH)
    require(isinstance(texture, ue.Texture2D), f"Not a Texture2D: {TEXTURE_PATH}")
    if not VERIFY and (texture.srgb or
                       texture.compression_settings != ue.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP):
        texture.set_editor_property("srgb", False)
        texture.set_editor_property(
            "compression_settings", ue.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
        require(ASSET.save_loaded_asset(texture, False), "Cannot save distant scenery grain")
    require(not texture.srgb, "Distant scenery grain must be linear")
    require(texture.compression_settings == ue.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP,
            "Distant scenery grain must use vector-displacement compression")
    ue.log(f"DISTANT_SCENERY_TEXTURE_CHECK {TEXTURE_PATH}")
    return texture


def main():
    if not VERIFY:
        import_glb()
    meshes = ensure_meshes()
    grain = ensure_grain()
    materials = ensure_materials(grain, VERIFY)
    require(len(meshes) == 2, "Expected exactly two fir LODs")
    require(len(materials) == 5, "Expected four live-air materials and the keep apertures")
    ue.log("DISTANT_SCENERY_OK " + ("readback" if VERIFY else "saved"))


main()
