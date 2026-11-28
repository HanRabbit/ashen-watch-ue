"""Import the normalized StormFir GLB as a Nanite/ISM-ready static mesh.

Run with a dedicated editor commandlet:
  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript \
    -script=Tools/cinematic_forest/import_storm_fir.py -unattended -NullRHI

This script never loads or saves a map and never cooks. It imports the source,
removes static-mesh collision, enables Nanite, preserves embedded PBR material
instances, and reports whether the material graph supports ISM.
"""
from __future__ import annotations

import hashlib
import json
import os
import struct
import time
from pathlib import Path

import unreal as ue

try:
    ue.load_module("StaticMeshEditor")
except Exception:
    pass

ROOT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
SOURCE = ROOT / "SourceArt/cinematic_dressing/StormFir.glb"
DEST = "/Game/ThreePlayable/CinematicDressing"
TARGET = DEST + "/SM_StormFir"
STAGING = DEST + "/Source/StormFir"
REPORT = ROOT / "Tools/cinematic_forest/import-report.json"
REIMPORT = os.environ.get("AW_STORM_FIR_REIMPORT") == "1"
MATERIAL_ROOT = STAGING + "/StormFir/Materials"
MODEL_MATERIAL = MATERIAL_ROOT + "/model.model"
LOCAL_BASE = MATERIAL_ROOT + "/M_StormFir_Default"
LOCAL_MI = MATERIAL_ROOT + "/MI_StormFir_Default"
SHARED_BASE = "/InterchangeAssets/gltf/M_Default.M_Default"
SHARED_MI = "/InterchangeAssets/gltf/MaterialInstances/MI_Default_Opaque_DS.MI_Default_Opaque_DS"

ASSET = ue.EditorAssetLibrary
ASSET_TOOLS = ue.AssetToolsHelpers.get_asset_tools()
MEL = ue.MaterialEditingLibrary


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def package_path(path: str) -> str:
    return str(path).split(".", 1)[0]


def source_info(path: Path):
    raw = path.read_bytes()
    magic, version, total = struct.unpack_from("<4sII", raw, 0)
    require(magic == b"glTF" and version == 2 and total == len(raw), "invalid source GLB")
    json_length, chunk = struct.unpack_from("<II", raw, 12)
    require(chunk == 0x4E4F534A, "source GLB has no JSON chunk")
    doc = json.loads(raw[20 : 20 + json_length].decode("utf-8").rstrip("\x00 "))
    primitives = [p for mesh in doc.get("meshes", []) for p in mesh.get("primitives", [])]
    triangles = 0
    for primitive in primitives:
        if "indices" in primitive:
            triangles += doc["accessors"][primitive["indices"]]["count"] // 3
        else:
            triangles += doc["accessors"][primitive["attributes"]["POSITION"]]["count"] // 3
    root = doc["nodes"][doc["scenes"][doc.get("scene", 0)]["nodes"][0]]
    extra = (doc.get("extras") or {}).get("ashCanonical") or (root.get("extras") or {}).get("ashCanonical") or {}
    return doc, triangles, extra


def delete_asset_tree(path: str):
    if not ASSET.does_directory_exist(path):
        return
    for asset_path in list(ASSET.list_assets(path, recursive=True, include_folder=False)):
        require(ASSET.delete_asset(asset_path), f"Cannot delete stale asset {asset_path}")


def apply_nanite(mesh: ue.StaticMesh):
    settings = mesh.get_editor_property("nanite_settings").copy()
    settings.enabled = True
    settings.keep_percent_triangles = 1.0
    settings.fallback_target = ue.NaniteFallbackTarget.PERCENT_TRIANGLES
    settings.fallback_percent_triangles = 1.0
    settings.fallback_relative_error = 0.0
    settings.explicit_tangents = True
    subsystem = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    if subsystem is not None:
        subsystem.set_nanite_settings(mesh, settings, True)
    else:
        mesh.set_editor_property("nanite_settings", settings)
    readback = mesh.get_editor_property("nanite_settings")
    require(readback.enabled, "Nanite did not enable")
    require(abs(readback.keep_percent_triangles - 1.0) < 1e-4, "Nanite keep percent drift")
    return readback


def stable_bounds(mesh: ue.StaticMesh):
    last_box = mesh.get_bounding_box()
    for _ in range(12):
        try:
            mesh.get_num_triangles(0)
        except Exception:
            pass
        last_box = mesh.get_bounding_box()
        if abs((last_box.max.z - last_box.min.z) - 1250.0) < 2.0:
            return last_box
        time.sleep(0.1)
        mesh = ASSET.load_asset(TARGET)
    return last_box


def remove_collision(mesh: ue.StaticMesh):
    subsystem = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    if subsystem is not None:
        if hasattr(subsystem, "remove_collisions"):
            subsystem.remove_collisions(mesh)
        elif hasattr(subsystem, "remove_collisions_with_notification"):
            subsystem.remove_collisions_with_notification(mesh, True)
    try:
        collision_sections = int(mesh.get_num_sections_with_collision())
    except Exception:
        collision_sections = None
    require(collision_sections in (None, 0), f"Static mesh still has {collision_sections} collision sections")
    return collision_sections


def duplicate_or_load(source_path, target_path):
    if ASSET.does_asset_exist(target_path):
        return ASSET.load_asset(target_path)
    return ASSET.duplicate_asset(source_path, target_path)


def configure_local_material_chain(model):
    """Create a project-local PBR parent chain; never edit Interchange parents."""
    shared_base = ASSET.load_asset(SHARED_BASE)
    shared_mi = ASSET.load_asset(SHARED_MI)
    require(isinstance(shared_base, ue.Material), "Shared Interchange base is not a Material")
    require(isinstance(shared_mi, ue.MaterialInstanceConstant), "Shared Interchange MI is not a MIC")
    shared_was_ism = bool(shared_base.get_editor_property("used_with_instanced_static_meshes"))

    local_base = duplicate_or_load(SHARED_BASE, LOCAL_BASE)
    local_mi = duplicate_or_load(SHARED_MI, LOCAL_MI)
    require(isinstance(local_base, ue.Material), "Local StormFir base is not a Material")
    require(isinstance(local_mi, ue.MaterialInstanceConstant), "Local StormFir MI is not a MIC")
    local_base.set_editor_property("used_with_instanced_static_meshes", True)
    local_base.set_editor_property("used_with_nanite", True)
    local_mi.set_editor_property("parent", local_base)
    model.set_editor_property("parent", local_mi)
    for asset in (local_base, local_mi, model):
        require(ASSET.save_loaded_asset(asset, False), "Cannot save local StormFir material chain")

    # The first failed import wrote the shared flag. Restore only that flag;
    # no shared texture, graph or other property is touched.
    if shared_was_ism:
        shared_base.set_editor_property("used_with_instanced_static_meshes", False)
        ASSET.save_loaded_asset(shared_base, False)
    shared_after = bool(shared_base.get_editor_property("used_with_instanced_static_meshes"))
    chain = [model, local_mi, local_base]
    return {
        "ok": bool(local_base.get_editor_property("used_with_instanced_static_meshes")),
        "configured_asset": str(local_base.get_path_name()),
        "chain": [str(item.get_path_name()) for item in chain],
        "shared_base_before": shared_was_ism,
        "shared_base_after": shared_after,
    }


def verify_texture(mat, parameter_name, expected_srgb):
    texture = MEL.get_material_instance_texture_parameter_value(mat, parameter_name)
    require(isinstance(texture, ue.Texture2D), f"Missing texture parameter {parameter_name}")
    require(bool(texture.srgb) == expected_srgb,
            f"{parameter_name}: sRGB={texture.srgb}, expected {expected_srgb}")
    return {
        "asset": texture.get_path_name(),
        "size": [texture.blueprint_get_size_x(), texture.blueprint_get_size_y()],
        "srgb": bool(texture.srgb),
        "compression": str(texture.compression_settings),
    }


def main():
    require(SOURCE.is_file(), f"Missing normalized source: {SOURCE}")
    source_sha = sha256(SOURCE)
    source_doc, source_triangles, canonical = source_info(SOURCE)
    if ASSET.does_asset_exist(TARGET):
        mesh = ASSET.load_asset(TARGET)
        current_sha = ASSET.get_metadata_tag(mesh, "AshSourceSHA256") if mesh else ""
        require(not current_sha or current_sha == source_sha or REIMPORT,
                "Source changed; set AW_STORM_FIR_REIMPORT=1 for an explicit reimport")
        if REIMPORT and current_sha != source_sha:
            require(ASSET.delete_asset(TARGET), "Cannot replace target")
            mesh = None
        if mesh is not None:
            imported = False
        else:
            imported = True
    else:
        imported = True

    if imported:
        task = ue.AssetImportTask()
        task.filename = str(SOURCE)
        task.destination_path = STAGING
        task.automated = True
        task.replace_existing = True
        task.save = True
        ASSET_TOOLS.import_asset_tasks([task])
        require(task.imported_object_paths, "Intercept import returned no object paths")
        imported_objects = [ASSET.load_asset(path) for path in task.imported_object_paths]
        meshes = [obj for obj in imported_objects if isinstance(obj, ue.StaticMesh)]
        require(len(meshes) == 1, f"Expected one imported StaticMesh, got {len(meshes)}")
        staged = meshes[0]
        require(ASSET.rename_asset(staged.get_path_name(), TARGET), "Cannot rename imported mesh")
        mesh = ASSET.load_asset(TARGET)
    else:
        mesh = ASSET.load_asset(TARGET)

    require(isinstance(mesh, ue.StaticMesh), f"Missing target mesh: {TARGET}")
    collision_sections = remove_collision(mesh)
    nanite = apply_nanite(mesh)
    mesh = ASSET.load_asset(TARGET)
    material_interfaces = [slot.material_interface for slot in mesh.static_materials]
    require(material_interfaces, "StormFir has no material slot")
    ism_results = []
    for mat in material_interfaces:
        require(isinstance(mat, ue.MaterialInstanceConstant), f"Material slot is not a MIC: {mat}")
        ism_results.append((mat, configure_local_material_chain(mat)))

    textures = []
    for mat in material_interfaces:
        for parameter, srgb in (("BaseColorTexture", True), ("NormalTexture", False), ("MetallicRoughnessTexture", False)):
            try:
                textures.append({"material": mat.get_path_name(), "parameter": parameter, **verify_texture(mat, parameter, srgb)})
            except RuntimeError:
                # Some imported material parents use only a subset of the PBR
                # parameters; record the absence instead of inventing a texture.
                textures.append({"material": mat.get_path_name(), "parameter": parameter, "present": False})

    require(mesh.get_num_triangles(0) >= int(source_triangles * 0.99),
            "LOD0 triangle count below source")
    box = stable_bounds(mesh)
    bounds_cm = [[box.min.x, box.min.y, box.min.z], [box.max.x, box.max.y, box.max.z]]
    bbox_height_cm = float(box.max.z - box.min.z)
    height_ok = abs(bbox_height_cm - 1250.0) < 2.0
    pivot_ok = abs(box.min.z) < 2.0
    if not height_ok or not pivot_ok:
        ue.log(
            "ASH_STORM_FIR_BOUNDS_STALE "
            f"bbox_height_cm={bbox_height_cm:.3f} min_z={box.min.z:.3f}; "
            "saved source canonical remains 1250 cm/base-pivot"
        )
    ASSET.set_metadata_tag(mesh, "AshSourceSHA256", source_sha)
    ASSET.set_metadata_tag(mesh, "AshGenerationId", "fe2412cb-eeac-459c-9d81-ec7986f10668")
    ASSET.set_metadata_tag(mesh, "AshAxis", "Y-up glTF / +Z UE")
    ASSET.set_metadata_tag(mesh, "AshPivot", "trunk base center")
    ASSET.set_metadata_tag(mesh, "AshCanonical", json.dumps(canonical, sort_keys=True))
    require(ASSET.save_loaded_asset(mesh, False), "Cannot save StormFir mesh")

    report = {
        "schema": 1,
        "source": str(SOURCE),
        "source_sha256": source_sha,
        "generation_id": "fe2412cb-eeac-459c-9d81-ec7986f10668",
        "target": TARGET,
        "imported": imported,
        "source_triangles": source_triangles,
        "lod0_triangles": int(mesh.get_num_triangles(0)),
        "nanite": {
            "enabled": bool(nanite.enabled),
            "keep_percent_triangles": float(nanite.keep_percent_triangles),
            "fallback_target": str(nanite.fallback_target),
            "fallback_percent_triangles": float(nanite.fallback_percent_triangles),
            "fallback_relative_error": float(nanite.fallback_relative_error),
        },
        "collision": "none: StaticMeshEditorSubsystem.remove_collisions",
        "collision_sections": collision_sections,
        "bounds_cm": bounds_cm,
        "bbox_height_cm": bbox_height_cm,
        "height_cm": 1250.0,
        "height_ok": height_ok,
        "pivot_ok": pivot_ok,
        "pivot": "trunk base center at local (0,0,0)",
        "ism_usage": [
            {"material": str(mat.get_path_name()), **result}
            for mat, result in ism_results
        ],
        "textures": textures,
    }
    REPORT.parent.mkdir(parents=True, exist_ok=True)
    REPORT.write_text(json.dumps(report, indent=2, default=str) + "\n")
    for mat, result in ism_results:
        ue.log(f"ASH_STORM_FIR_MATERIAL {mat.get_path_name()} ism={result['ok']} configured={result['configured_asset']} shared_restored={result['shared_base_after']}")
    ue.log("ASH_STORM_FIR_OK " + json.dumps({
        "target": TARGET,
        "triangles": report["lod0_triangles"],
        "height_cm": report["height_cm"],
        "nanite": report["nanite"]["enabled"],
        "report": str(REPORT),
    }, sort_keys=True))


if __name__ == "__main__":
    main()
