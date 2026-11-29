"""Apply the prepared chapel candle correction to the two live furniture LOD0s.

Run split_three_sections.py --chapel-candles-only first. Use only a coordinated
Editor session. This script never opens or saves a map, reimports other scene
layers, changes materials, or touches the collision-owning original furniture.
"""
import hashlib
import json
from pathlib import Path

import unreal as ue


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def main():
    root = Path(ue.Paths.project_dir()).resolve()
    report = json.loads((root / "Saved/ChapelPropContact/furniture.json").read_text())
    filename = root / "Saved/ChapelPropContact/furniture.sections.glb"
    require(hashlib.sha256(filename.read_bytes()).hexdigest() == report["generated_glb_sha256"],
            "Prepared furniture GLB does not match the manifest")
    require(report["layer"] == "furniture", "Expected only furniture")
    ue.load_module("StaticMeshEditor")
    meshes = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    assets = ue.EditorAssetLibrary
    staging = "/Game/__ChapelCandleContactStaging"
    require(not assets.list_assets(staging, recursive=True) if assets.does_directory_exist(staging) else True,
            "Temporary chapel staging folder is not empty")
    task = ue.AssetImportTask()
    task.filename = str(filename)
    task.destination_path = staging
    task.automated = True
    task.save = False
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    staged = {a.get_name(): a for a in task.get_objects() if isinstance(a, ue.StaticMesh)}
    require(set(staged) == {v["node"] for v in report["variants"]}, "Wrong staged meshes")

    plan = []
    suffixes = {"opaque": "OpaqueNanite", "nonopaque": "NonOpaque"}
    for variant in report["variants"]:
        target = "/Game/ThreePlayable/Scene/Nanite/SM_AW_Scene_Furniture_" + suffixes[variant["variant"]]
        require(variant["target"] == target, f"Unexpected destination: {variant['target']}")
        live = ue.load_asset(target)
        src = staged[variant["node"]]
        require(isinstance(live, ue.StaticMesh), f"Missing live mesh: {target}")
        original = [slot.material_interface for slot in live.static_materials]
        by_name = {m.get_name(): m for m in original}
        names = [slot.material_interface.get_name() for slot in src.static_materials]
        require(len(by_name) == len(names) and set(names) == set(by_name), f"Material drift: {target}")
        for i, name in enumerate(names):
            src.set_material(i, by_name[name])
        count = live.get_num_triangles(0)
        require(src.get_num_triangles(0) == count, f"LOD0 triangle count drift: {target}")
        plan.append((live, src, original, count, meshes.get_nanite_settings(live).enabled))

    for live, src, materials, count, nanite in plan:
        meshes.set_lod_build_settings(src, 0, meshes.get_lod_build_settings(live, 0))
        require(meshes.set_lod_from_static_mesh(live, 0, src, 0, True) == 0,
                f"Could not copy corrected LOD0: {live.get_name()}")
        require([slot.material_interface for slot in live.static_materials] == materials
                and meshes.get_nanite_settings(live).enabled == nanite
                and live.get_num_triangles(0) == count, f"Unexpected LOD0 change: {live.get_name()}")

    for live, _, _, count, _ in plan:
        require(assets.save_loaded_asset(live, False), f"Could not save {live.get_name()}")
        ue.log(f"ASH_CHAPEL_CANDLE_SEATED {live.get_name()} lod0={count}")
    require(assets.delete_directory(staging), "Could not clean the temporary chapel import")


main()
