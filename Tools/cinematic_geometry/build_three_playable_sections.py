"""Import alpha-sectioned ThreePlayable geometry and bind original ThreeOriginal MIs.

Run:
  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript \
    -script=Tools/cinematic_geometry/build_three_playable_sections.py \
    -unattended -NullRHI -NoSound

No level is loaded or saved. well, ThreeOriginal and all map packages are out of
scope. The generated placeholder glTF materials are staging-only; every final
mesh slot is rebound to its original /Game/ThreeOriginal material asset.
"""
from __future__ import annotations

import json
from pathlib import Path

import unreal as ue

PROJECT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
MANIFEST_PATH = PROJECT / "Saved/CinematicGeometry/sections.json"
REPORT_PATH = PROJECT / "Saved/CinematicGeometry/sections-import.json"
DEST_ROOT = "/Game/ThreePlayable/Scene/Nanite"
STAGING_ROOT = "/Game/__ThreeSectionStaging"
ASSET = ue.EditorAssetLibrary


def require(ok: bool, message: str) -> None:
    if not ok:
        raise RuntimeError(message)


def package_path(asset) -> str:
    return asset.get_path_name().split(".")[0] if asset else ""


def delete_tree(path: str) -> None:
    if not ASSET.does_directory_exist(path):
        return
    for asset_path in sorted(ASSET.list_assets(path, recursive=True), reverse=True):
        require(ASSET.delete_asset(asset_path), f"Cannot delete staged asset {asset_path}")
    if ASSET.does_directory_exist(path):
        ASSET.delete_directory(path)


def mesh_bounds(mesh) -> tuple[list[float], list[float]]:
    box = mesh.get_bounding_box()
    return (
        [float(box.min.x), float(box.min.y), float(box.min.z)],
        [float(box.max.x), float(box.max.y), float(box.max.z)],
    )


def expected_ue_bounds(bounds_gltf: dict) -> tuple[list[float], list[float]]:
    lo, hi = bounds_gltf["min"], bounds_gltf["max"]
    return (
        [100.0 * lo[0], 100.0 * lo[2], 100.0 * lo[1]],
        [100.0 * hi[0], 100.0 * hi[2], 100.0 * hi[1]],
    )


def static_meshes_under(path: str) -> list:
    result = []
    for asset_path in ASSET.list_assets(path, recursive=True):
        asset = ASSET.load_asset(asset_path)
        if isinstance(asset, ue.StaticMesh):
            result.append(asset)
    return result


def source_material_map(source_mesh) -> dict[str, object]:
    result = {}
    for slot in source_mesh.static_materials:
        material = slot.material_interface
        if material:
            result[material.get_name()] = material
    return result


def match_material(current, source_by_name: dict[str, object]):
    name = current.get_name() if current else ""
    if name in source_by_name:
        return source_by_name[name], name
    candidates = sorted(
        (source_name for source_name in source_by_name if name.startswith(source_name) or source_name in name),
        key=len,
        reverse=True,
    )
    if candidates and not any(other != candidates[0] and len(other) == len(candidates[0]) for other in candidates[1:]):
        return source_by_name[candidates[0]], candidates[0]
    raise RuntimeError(f"Cannot map imported material {name!r} to an original ThreeOriginal material")


def apply_nanite(mesh, enabled: bool) -> dict:
    subsystem = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    require(subsystem is not None, "StaticMeshEditorSubsystem unavailable")
    settings = mesh.get_editor_property("nanite_settings").copy()
    settings.enabled = enabled
    if enabled:
        settings.set_editor_property("keep_percent_triangles", 1.0)
        settings.set_editor_property("fallback_target", ue.NaniteFallbackTarget.PERCENT_TRIANGLES)
        settings.set_editor_property("fallback_percent_triangles", 1.0)
        settings.set_editor_property("fallback_relative_error", 0.0)
    subsystem.set_nanite_settings(mesh, settings, True)
    require(ASSET.save_loaded_asset(mesh, False), f"Cannot save Nanite settings for {mesh.get_name()}")
    readback = mesh.get_editor_property("nanite_settings")
    return {
        "enabled": bool(readback.enabled),
        "keep_percent_triangles": float(readback.keep_percent_triangles),
        "fallback_target": str(readback.fallback_target),
        "fallback_percent_triangles": float(readback.fallback_percent_triangles),
        "fallback_relative_error": float(readback.fallback_relative_error),
    }


def import_layer(layer: dict) -> list[dict]:
    source_mesh = ue.load_asset(layer["source_ue_mesh"])
    require(isinstance(source_mesh, ue.StaticMesh), f"Missing source mesh {layer['source_ue_mesh']}")
    source_by_name = source_material_map(source_mesh)
    require(source_by_name, f"No source materials on {layer['source_ue_mesh']}")

    staging = f"{STAGING_ROOT}/{layer['layer']}"
    delete_tree(staging)
    task = ue.AssetImportTask()
    task.filename = layer["generated_glb"]
    task.destination_path = staging
    task.automated = True
    task.replace_existing = True
    task.save = True
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    require(task.imported_object_paths, f"No objects imported from {layer['generated_glb']}")

    imported = static_meshes_under(staging)
    imported_by_name = {mesh.get_name(): mesh for mesh in imported}
    ue.log(f"ASH_SECTION_IMPORTED {layer['layer']} " + ",".join(sorted(imported_by_name)))
    records = []
    for variant in layer["variants"]:
        node = variant["node"]
        if len(layer["variants"]) == 1 and len(imported) == 1:
            # Interchange names single-mesh imports after the glTF scene.
            mesh = imported[0]
        else:
            require(node in imported_by_name, f"{layer['layer']}: missing imported mesh {node}; got {sorted(imported_by_name)}")
            mesh = imported_by_name[node]
        expected_materials = len(variant["unique_material_names"])
        require(len(mesh.static_materials) == expected_materials,
                f"{node}: slots {len(mesh.static_materials)} != expected {expected_materials}")

        bound_by_source = {}
        for index, slot in enumerate(mesh.static_materials):
            material, source_name = match_material(slot.material_interface, source_by_name)
            mesh.set_material(index, material)
            bound_by_source[source_name] = package_path(material)
        require(ASSET.save_loaded_asset(mesh, False), f"Cannot save material binding {node}")

        target = variant["target"]
        if ASSET.does_asset_exist(target):
            require(ASSET.delete_asset(target), f"Cannot replace {target}")
        require(ASSET.rename_asset(mesh.get_path_name(), target), f"Cannot move {mesh.get_path_name()} -> {target}")
        final = ue.load_asset(target)
        require(isinstance(final, ue.StaticMesh), f"Missing final mesh {target}")

        final_material_paths = [package_path(slot.material_interface) for slot in final.static_materials]
        require(all(path.startswith(layer["source_materials_root"] + "/") for path in final_material_paths),
                f"{target}: not all slots bound to original MIs: {final_material_paths}")
        expected_count = len(variant["unique_material_names"])
        require(len(final_material_paths) == expected_count, f"{target}: final slot count drift")

        expected_triangles = int(variant["triangles"])
        nanite = apply_nanite(final, bool(variant["nanite"]))
        actual_triangles = int(final.get_num_triangles(0))
        require(0.99 * expected_triangles <= actual_triangles <= expected_triangles,
                f"{target}: LOD0 {actual_triangles} != source section {expected_triangles}")

        if variant["nanite"]:
            require(nanite["enabled"], f"{target}: Nanite did not enable")
            require(abs(nanite["keep_percent_triangles"] - 1.0) < 1e-4, f"{target}: keep != 100%")
            require("PERCENT_TRIANGLES" in nanite["fallback_target"], f"{target}: fallback target not percent")
            require(abs(nanite["fallback_percent_triangles"] - 1.0) < 1e-4, f"{target}: fallback != 100%")
            require(abs(nanite["fallback_relative_error"]) < 1e-4, f"{target}: fallback error still overrides percent")
        else:
            require(not nanite["enabled"], f"{target}: nonopaque must stay non-Nanite")

        lo, hi = mesh_bounds(final)
        elo, ehi = expected_ue_bounds(variant["bounds_gltf"])
        drift = max(abs(a - b) for a, b in zip(lo + hi, elo + ehi))
        require(drift <= 1.0, f"{target}: bounds drift {drift:.3f} cm")

        record = {
            "layer": layer["layer"],
            "variant": variant["variant"],
            "asset": target,
            "source_mesh": layer["source_ue_mesh"],
            "source_glb": layer["source_glb"],
            "triangles": actual_triangles,
            "source_section_triangles": expected_triangles,
            "bounds_cm": {"min": lo, "max": hi},
            "material_paths": final_material_paths,
            "material_bindings": bound_by_source,
            "nanite": nanite,
            "attributes": variant["attributes"],
            "source_has_tangent_attribute": layer["source_has_tangent_attribute"],
        }
        records.append(record)
        ue.log(
            "ASH_SECTION_ASSET "
            f"{layer['layer']} {variant['variant']} {target} tris={actual_triangles}/{expected_triangles} "
            f"slots={len(final_material_paths)} nanite={nanite['enabled']} attrs={','.join(variant['attributes'])}"
        )

    return records


def main() -> None:
    ue.load_module("StaticMeshEditor")
    manifest = json.loads(MANIFEST_PATH.read_text())
    require(manifest.get("well_untouched") is True, "Manifest must mark well as untouched")
    # Start from a clean generated-only folder. Never touches ThreeOriginal or maps.
    delete_tree(DEST_ROOT)
    delete_tree(STAGING_ROOT)
    require(ASSET.make_directory(DEST_ROOT), f"Cannot create {DEST_ROOT}")
    require(ASSET.make_directory(STAGING_ROOT), f"Cannot create {STAGING_ROOT}")

    records = []
    for layer in manifest["layers"]:
        records.extend(import_layer(layer))

    delete_tree(STAGING_ROOT)
    require(not ASSET.does_directory_exist(STAGING_ROOT), "Staging directory was not removed")

    payload = {
        "version": 1,
        "source_manifest": str(MANIFEST_PATH),
        "unchanged": ["/Game/Maps/ThreeOriginal", "/Game/Maps/ThreePlayable", "/Game/Maps/Blockout", "/Game/ThreeOriginal/well"],
        "assets": records,
    }
    REPORT_PATH.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    ue.log(
        "ASH_SECTION_IMPORT_OK "
        f"{len(records)} assets, {sum(1 for r in records if r['variant']=='opaque')} opaque Nanite, "
        f"{sum(1 for r in records if r['variant']=='nonopaque')} nonopaque, report={REPORT_PATH}"
    )


main()
