"""Import the offline KeepCut GLB into ThreePlayable-only assets.

Run this commandlet manually. It never loads or saves a level and never imports
the RidgeKeep PBR asset; that asset is owned by the user's PBR pipeline.
"""
from __future__ import annotations

import json
from pathlib import Path

import unreal as ue

PROJECT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
MANIFEST_PATH = PROJECT / "Tools/cinematic_keep/generated/keep_cut_manifest.json"
REPORT_PATH = PROJECT / "Tools/cinematic_keep/generated/import-report.json"
GLB = PROJECT / "Tools/cinematic_keep/generated/SceneryKeepCut.glb"
FOUNDATION_GLB = PROJECT / "Tools/cinematic_keep/generated/RidgeKeepFoundation.glb"
PLACEMENT_PATH = PROJECT / "Tools/cinematic_keep/generated/ridge_keep_placement.json"
DEST = "/Game/ThreePlayable/DistantScenery/KeepCut"
STAGING = "/Game/__KeepCutStaging"
RIDGE_KEEP = "/Game/ThreePlayable/CinematicDressing/SM_RidgeKeep"
FOUNDATION_TARGET = "/Game/ThreePlayable/DistantScenery/KeepCut/SM_RidgeKeepFoundation"
FOUNDATION_MATERIAL = "/Game/ThreePlayable/DistantScenery/Materials/M_AshDistantSceneryStone"


def require(ok: bool, message: str) -> None:
    if not ok:
        raise RuntimeError(message)


def package_path(asset) -> str:
    return asset.get_path_name().split(".")[0] if asset else ""


def delete_tree(path: str) -> None:
    if not ue.EditorAssetLibrary.does_directory_exist(path):
        return
    for asset_path in sorted(ue.EditorAssetLibrary.list_assets(path, recursive=True), reverse=True):
        require(ue.EditorAssetLibrary.delete_asset(asset_path), f"Cannot delete staged asset {asset_path}")
    if ue.EditorAssetLibrary.does_directory_exist(path):
        ue.EditorAssetLibrary.delete_directory(path)


def static_meshes_under(path: str) -> list:
    result = []
    if not ue.EditorAssetLibrary.does_directory_exist(path):
        return result
    for asset_path in ue.EditorAssetLibrary.list_assets(path, recursive=True):
        asset = ue.EditorAssetLibrary.load_asset(asset_path)
        if isinstance(asset, ue.StaticMesh):
            result.append(asset)
    return result


def apply_nanite(mesh, enabled: bool) -> dict:
    subsystem = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    settings = mesh.get_editor_property("nanite_settings").copy()
    settings.enabled = enabled
    if enabled:
        settings.set_editor_property("keep_percent_triangles", 1.0)
        settings.set_editor_property("fallback_target", ue.NaniteFallbackTarget.PERCENT_TRIANGLES)
        settings.set_editor_property("fallback_percent_triangles", 1.0)
        settings.set_editor_property("fallback_relative_error", 0.0)
    if subsystem:
        subsystem.set_nanite_settings(mesh, settings, True)
    else:
        mesh.set_editor_property("nanite_settings", settings)
    require(ue.EditorAssetLibrary.save_loaded_asset(mesh, False), f"Cannot save Nanite settings for {mesh.get_name()}")
    readback = mesh.get_editor_property("nanite_settings")
    return {
        "enabled": bool(readback.enabled),
        "keep_percent_triangles": float(readback.keep_percent_triangles),
        "fallback_target": str(readback.fallback_target),
        "fallback_percent_triangles": float(readback.fallback_percent_triangles),
        "fallback_relative_error": float(readback.fallback_relative_error),
    }


def mesh_bounds(mesh) -> list[float]:
    box = mesh.get_bounding_box()
    return [float(box.min.x), float(box.min.y), float(box.min.z), float(box.max.x), float(box.max.y), float(box.max.z)]


def expected_ue_bounds(bounds_gltf: dict) -> list[float]:
    lo, hi = bounds_gltf["min"], bounds_gltf["max"]
    return [100.0 * lo[0], 100.0 * lo[2], 100.0 * lo[1], 100.0 * hi[0], 100.0 * hi[2], 100.0 * hi[1]]


def import_glb(path: Path, destination: str) -> None:
    task = ue.AssetImportTask()
    task.filename = str(path)
    task.destination_path = destination
    task.automated = True
    task.replace_existing = True
    task.save = True
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    require(task.imported_object_paths, f"No objects imported from {path}")


def match_mesh(spec: dict, meshes: list):
    token = spec["kind"].lower()
    matches = [mesh for mesh in meshes if token in mesh.get_name().lower()]
    if len(matches) == 1:
        return matches[0]
    if len(meshes) == 1:
        return meshes[0]
    raise RuntimeError(f"Cannot identify imported mesh for {spec['kind']}; got {[m.get_name() for m in meshes]}")


def main() -> None:
    require(GLB.is_file(), f"Run Tools/cinematic_keep/cut_scenery_keep.py first; missing {GLB}")
    require(FOUNDATION_GLB.is_file(), f"Run Tools/cinematic_keep/fit_ridge_keep.py first; missing {FOUNDATION_GLB}")
    manifest = json.loads(MANIFEST_PATH.read_text())
    placement = json.loads(PLACEMENT_PATH.read_text())
    require(manifest.get("well_untouched") is True, "Manifest must keep well untouched")
    ue.load_module("StaticMeshEditor")

    delete_tree(DEST)
    delete_tree(STAGING)
    require(ue.EditorAssetLibrary.make_directory(DEST), f"Cannot create {DEST}")
    require(ue.EditorAssetLibrary.make_directory(STAGING), f"Cannot create {STAGING}")

    import_glb(GLB, STAGING)
    import_glb(FOUNDATION_GLB, STAGING)

    imported = static_meshes_under(STAGING)
    ue.log("ASH_KEEP_CUT_IMPORTED " + ",".join(sorted(m.get_name() for m in imported)))
    records = []
    for spec in manifest["meshes"]:
        mesh = match_mesh(spec, imported)
        target = spec["target_package"]
        if ue.EditorAssetLibrary.does_asset_exist(target):
            require(ue.EditorAssetLibrary.delete_asset(target), f"Cannot replace {target}")
        require(ue.EditorAssetLibrary.rename_asset(mesh.get_path_name(), target), f"Cannot move {mesh.get_path_name()} -> {target}")
        final = ue.EditorAssetLibrary.load_asset(target)
        require(isinstance(final, ue.StaticMesh), f"Missing final mesh {target}")

        material = ue.load_asset(spec["base_material"])
        require(isinstance(material, ue.MaterialInterface), f"Missing base material {spec['base_material']}")
        require(len(final.static_materials) >= 1, f"{target}: imported mesh has no material slot")
        final.set_material(0, material)
        require(ue.EditorAssetLibrary.save_loaded_asset(final, False), f"Cannot save material slot for {target}")

        expected_triangles = int(spec["kept_triangles"])
        nanite = apply_nanite(final, bool(spec["nanite"]))
        actual_triangles = int(final.get_num_triangles(0))
        require(0.99 * expected_triangles <= actual_triangles <= expected_triangles,
                f"{target}: LOD0 {actual_triangles} != kept section {expected_triangles}")
        if spec["nanite"]:
            require(nanite["enabled"], f"{target}: Nanite did not enable")
            require(abs(nanite["keep_percent_triangles"] - 1.0) < 1e-4, f"{target}: keep != 100%")
            require("PERCENT_TRIANGLES" in nanite["fallback_target"], f"{target}: fallback target not percent")
            require(abs(nanite["fallback_percent_triangles"] - 1.0) < 1e-4, f"{target}: fallback != 100%")
            require(abs(nanite["fallback_relative_error"]) < 1e-4, f"{target}: fallback error overrides percent")
        else:
            require(not nanite["enabled"], f"{target}: Apertures must remain non-Nanite")

        expected_bounds = expected_ue_bounds(spec["kept_bounds_gltf"])
        actual_bounds = mesh_bounds(final)
        drift = max(abs(a - b) for a, b in zip(actual_bounds, expected_bounds))
        require(drift <= 1.0, f"{target}: bounds drift {drift:.3f} cm")
        require(package_path(final.static_materials[0].material_interface) == spec["base_material"], f"{target}: wrong material slot")
        records.append({
            "kind": spec["kind"],
            "asset": target,
            "triangles": actual_triangles,
            "source_section_triangles": expected_triangles,
            "bounds_cm": actual_bounds,
            "material": spec["base_material"],
            "nanite": nanite,
        })
        ue.log(
            "ASH_KEEP_CUT_ASSET "
            f"{spec['kind']} {target} tris={actual_triangles}/{expected_triangles} "
            f"nanite={nanite['enabled']} material={spec['base_material']}"
        )

    # The foundation is generated from the actual RidgeKeep bottom hull and
    # terrain edge samples. It shares the Stone MID and is Nanite-enabled.
    foundation_mesh = match_mesh({"kind": "Foundation"}, imported)
    if ue.EditorAssetLibrary.does_asset_exist(FOUNDATION_TARGET):
        require(ue.EditorAssetLibrary.delete_asset(FOUNDATION_TARGET), f"Cannot replace {FOUNDATION_TARGET}")
    require(ue.EditorAssetLibrary.rename_asset(foundation_mesh.get_path_name(), FOUNDATION_TARGET),
            f"Cannot move {foundation_mesh.get_path_name()} -> {FOUNDATION_TARGET}")
    foundation = ue.EditorAssetLibrary.load_asset(FOUNDATION_TARGET)
    require(isinstance(foundation, ue.StaticMesh), f"Missing final foundation {FOUNDATION_TARGET}")
    foundation_material = ue.load_asset(FOUNDATION_MATERIAL)
    require(isinstance(foundation_material, ue.MaterialInterface), f"Missing foundation material {FOUNDATION_MATERIAL}")
    require(len(foundation.static_materials) >= 1, f"{FOUNDATION_TARGET}: no material slot")
    foundation.set_material(0, foundation_material)
    require(ue.EditorAssetLibrary.save_loaded_asset(foundation, False), f"Cannot bind {FOUNDATION_TARGET} material")
    foundation_nanite = apply_nanite(foundation, True)
    expected_foundation_triangles = int(placement["foundation_triangles"])
    actual_foundation_triangles = int(foundation.get_num_triangles(0))
    require(0.99 * expected_foundation_triangles <= actual_foundation_triangles <= expected_foundation_triangles,
            f"{FOUNDATION_TARGET}: LOD0 {actual_foundation_triangles} != {expected_foundation_triangles}")
    require(foundation_nanite["enabled"], f"{FOUNDATION_TARGET}: Nanite did not enable")
    require(abs(foundation_nanite["keep_percent_triangles"] - 1.0) < 1e-4, f"{FOUNDATION_TARGET}: keep != 100%")
    require("PERCENT_TRIANGLES" in foundation_nanite["fallback_target"], f"{FOUNDATION_TARGET}: fallback target not percent")
    require(abs(foundation_nanite["fallback_percent_triangles"] - 1.0) < 1e-4, f"{FOUNDATION_TARGET}: fallback != 100%")
    require(abs(foundation_nanite["fallback_relative_error"]) < 1e-4, f"{FOUNDATION_TARGET}: fallback error overrides percent")
    expected_foundation_bounds = placement["foundation_local_bounds_ue_cm"]
    actual_foundation_bounds = mesh_bounds(foundation)
    foundation_drift = max(abs(a - b) for a, b in zip(actual_foundation_bounds, sum(expected_foundation_bounds, [])))
    require(foundation_drift <= 1.0, f"{FOUNDATION_TARGET}: bounds drift {foundation_drift:.3f} cm")
    require(package_path(foundation.static_materials[0].material_interface) == FOUNDATION_MATERIAL,
            f"{FOUNDATION_TARGET}: wrong material slot")
    records.append({
        "kind": "Foundation",
        "asset": FOUNDATION_TARGET,
        "triangles": actual_foundation_triangles,
        "source_section_triangles": expected_foundation_triangles,
        "bounds_cm": actual_foundation_bounds,
        "material": FOUNDATION_MATERIAL,
        "nanite": foundation_nanite,
    })
    ue.log(
        "ASH_KEEP_CUT_ASSET "
        f"Foundation {FOUNDATION_TARGET} tris={actual_foundation_triangles}/{expected_foundation_triangles} "
        f"nanite={foundation_nanite['enabled']} material={FOUNDATION_MATERIAL}"
    )

    delete_tree(STAGING)
    require(not ue.EditorAssetLibrary.does_directory_exist(STAGING), "KeepCut staging directory remains")

    ridge_keep_present = ue.EditorAssetLibrary.does_asset_exist(RIDGE_KEEP)
    if not ridge_keep_present:
        ue.log("ASH_KEEP_RIDGEKEEP_MISSING " + RIDGE_KEEP + " (KeepCut imported; runtime will keep old keep until the PBR asset exists)")
    payload = {
        "version": 1,
        "source_glb": str(GLB),
        "source_manifest": str(MANIFEST_PATH),
        "source_placement": str(PLACEMENT_PATH),
        "ridge_keep_present": bool(ridge_keep_present),
        "ridge_keep": RIDGE_KEEP,
        "assets": records,
    }
    REPORT_PATH.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    ue.log(
        "ASH_KEEP_CUT_IMPORT_OK "
        f"{len(records)} assets, ridge_keep_present={ridge_keep_present}, report={REPORT_PATH}"
    )


main()
