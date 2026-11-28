"""Import the original Three.js character cast into the isolated UE character root.

Run:
  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript \
    -script=Tools/ue/import_characters.py -unattended -NullRHI

Optional:
  AW_CHARACTER_SOURCE=/path/to/public/models/characters
  AW_CHARACTER_REIMPORT=1
  AW_CHARACTER_VERIFY=1

The script never loads or saves a map. Every imported/generated asset stays under
/Game/ThreePlayable/Characters. Re-running without AW_CHARACTER_REIMPORT verifies and
reuses the existing assets.
"""
from __future__ import annotations

import os
from pathlib import Path

import unreal as ue

DEST = "/Game/ThreePlayable/Characters"
PROJECT = Path(ue.Paths.project_dir()).resolve()
PUBLIC_DEFAULT = Path("/tmp/aw-clean/public/models/characters")
SOURCE = Path(os.environ.get("AW_CHARACTER_SOURCE", PUBLIC_DEFAULT)).resolve()
AUX_SOURCE = PROJECT / "Tools/ue/character_generated/character_aux.glb"
GAIT_SOURCE = PROJECT / "Tools/ue/character_generated/hunter_gait.glb"
REIMPORT = os.environ.get("AW_CHARACTER_REIMPORT") == "1"
VERIFY_ONLY = os.environ.get("AW_CHARACTER_VERIFY") == "1"
ASSET = ue.EditorAssetLibrary

REQUIRED = {
    f"{DEST}/Hunter/hunter/SkeletalMeshes/hunter.hunter": ue.SkeletalMesh,
    f"{DEST}/Hunter/hunter/SkeletalMeshes/hunter_Skeleton.hunter_Skeleton": ue.Skeleton,
    f"{DEST}/Hunter/hunter/SkeletalMeshes/hunter_Anim.hunter_Anim": ue.AnimSequence,
    f"{DEST}/Reaper/reaper/StaticMeshes/Object_7.Object_7": ue.StaticMesh,
    f"{DEST}/Aux/character_aux/StaticMeshes/SM_AW_WatchmanCloak.SM_AW_WatchmanCloak": ue.StaticMesh,
    f"{DEST}/Aux/character_aux/StaticMeshes/SM_AW_WatchmanMantle.SM_AW_WatchmanMantle": ue.StaticMesh,
    f"{DEST}/Aux/character_aux/StaticMeshes/SM_AW_WatchmanHood.SM_AW_WatchmanHood": ue.StaticMesh,
    f"{DEST}/Aux/character_aux/StaticMeshes/SM_AW_WatchmanHoodFront.SM_AW_WatchmanHoodFront": ue.StaticMesh,
    f"{DEST}/Aux/character_aux/StaticMeshes/SM_AW_WraithBody.SM_AW_WraithBody": ue.StaticMesh,
    f"{DEST}/Aux/character_aux/StaticMeshes/SM_AW_WraithHead.SM_AW_WraithHead": ue.StaticMesh,
    f"{DEST}/Aux/character_aux/StaticMeshes/SM_AW_WraithUpperLeg.SM_AW_WraithUpperLeg": ue.StaticMesh,
    f"{DEST}/Aux/character_aux/StaticMeshes/SM_AW_WraithLowerLeg.SM_AW_WraithLowerLeg": ue.StaticMesh,
    f"{DEST}/TripoWatchkeeper/tripo-watchkeeper/SkeletalMeshes/tripo-watchkeeper.tripo-watchkeeper": ue.SkeletalMesh,
    f"{DEST}/TripoWatchkeeper/tripo-watchkeeper/SkeletalMeshes/tripo-watchkeeperstanding_relax.tripo-watchkeeperstanding_relax": ue.AnimSequence,
    f"{DEST}/TripoWatchkeeper/tripo-watchkeeper/SkeletalMeshes/tripo-watchkeeperwalk.tripo-watchkeeperwalk": ue.AnimSequence,
    f"{DEST}/TripoWatchkeeper/tripo-watchkeeper/SkeletalMeshes/tripo-watchkeeperrun.tripo-watchkeeperrun": ue.AnimSequence,
    f"{DEST}/HunterGait/hunter_gait/SkeletalMeshes/hunter_gait.hunter_gait": ue.SkeletalMesh,
    f"{DEST}/HunterGait/hunter_gait/SkeletalMeshes/hunter_gaitIdle.hunter_gaitIdle": ue.AnimSequence,
    f"{DEST}/HunterGait/hunter_gait/SkeletalMeshes/hunter_gaitAW_Watchman_Walk.hunter_gaitAW_Watchman_Walk": ue.AnimSequence,
    f"{DEST}/HunterGait/hunter_gait/SkeletalMeshes/hunter_gaitAW_Watchman_Jog.hunter_gaitAW_Watchman_Jog": ue.AnimSequence,
    f"{DEST}/HunterGait/hunter_gait/SkeletalMeshes/hunter_gaitAW_Watchman_Sprint.hunter_gaitAW_Watchman_Sprint": ue.AnimSequence,
}

TEXTURES = [
    f"{DEST}/Textures/fabric_color.fabric_color",
    f"{DEST}/Textures/fabric_normal.fabric_normal",
    f"{DEST}/Textures/fabric_rough.fabric_rough",
    f"{DEST}/Textures/leather_color.leather_color",
    f"{DEST}/Textures/leather_normal.leather_normal",
    f"{DEST}/Textures/leather_rough.leather_rough",
]


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def import_file(path: Path, destination: str):
    require(path.is_file(), f"Missing source file: {path}")
    task = ue.AssetImportTask()
    task.filename = str(path)
    task.destination_path = destination
    task.automated = True
    task.replace_existing = True
    task.save = True
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    require(task.imported_object_paths, f"Interchange imported no assets from {path}")
    print(f"CHARACTER_IMPORTED {path.name}: {len(task.imported_object_paths)} assets", flush=True)


def missing_assets():
    return [path for path in REQUIRED if not ASSET.does_asset_exist(path)]


def disable_character_nanite():
    """Small animated character meshes stay on normal LOD0 in cooked packages."""
    changed = 0
    for path in ASSET.list_assets(DEST, recursive=True, include_folder=False):
        mesh = ue.load_asset(path)
        if not isinstance(mesh, ue.StaticMesh):
            continue
        settings = mesh.get_editor_property("nanite_settings")
        if not settings.enabled:
            continue
        updated = settings.copy()
        updated.enabled = False
        mesh.set_editor_property("nanite_settings", updated)
        require(ASSET.save_loaded_asset(mesh, False), f"Cannot save non-Nanite character mesh: {path}")
        changed += 1
    print(f"CHARACTER_NANITE_DISABLED changed={changed} (normal LOD0 only)", flush=True)


def link_hunter_gait_skeleton():
    """The baked mesh has its own skeleton asset; both are exported from Hunter."""
    hunter = ue.load_asset(f"{DEST}/Hunter/hunter/SkeletalMeshes/hunter.hunter")
    gait = ue.load_asset(f"{DEST}/HunterGait/hunter_gait/SkeletalMeshes/hunter_gait.hunter_gait")
    require(hunter is not None and gait is not None, "Hunter gait compatibility assets are missing")
    require(hunter.skeleton is not None and gait.skeleton is not None, "Hunter gait skeleton is missing")
    changed = False
    if gait.skeleton not in list(hunter.skeleton.compatible_skeletons):
        hunter.skeleton.add_compatible_skeleton(gait.skeleton)
        changed = True
    if hunter.skeleton not in list(gait.skeleton.compatible_skeletons):
        gait.skeleton.add_compatible_skeleton(hunter.skeleton)
        changed = True
    if changed:
        require(ASSET.save_loaded_asset(hunter.skeleton, False), "Cannot save compatible Hunter skeleton")
        require(ASSET.save_loaded_asset(gait.skeleton, False), "Cannot save compatible baked gait skeleton")
    print("CHARACTER_GAIT_SKELETON_LINKED", flush=True)


def ensure_watchman_cloth_material():
    """Build a deterministic dark fabric material; imported glTF factor-only cloth
    can read as pale grey under the game's lighting/LUT."""
    material_path = f"{DEST}/Aux/M_AW_WatchmanCloth"
    texture = ue.load_asset(f"{DEST}/Textures/fabric_color.fabric_color")
    require(isinstance(texture, ue.Texture2D), "Missing fabric_color texture")
    if ASSET.does_asset_exist(material_path):
        require(ASSET.delete_asset(material_path), "Cannot replace stale M_AW_WatchmanCloth")
    material = ue.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_AW_WatchmanCloth", f"{DEST}/Aux", ue.Material, ue.MaterialFactoryNew())
    require(material is not None, "Cannot create M_AW_WatchmanCloth")
    material.set_editor_property("two_sided", True)
    mel = ue.MaterialEditingLibrary
    sample = mel.create_material_expression(
        material, ue.MaterialExpressionTextureSampleParameter2D, -700, 0)
    sample.set_editor_property("parameter_name", "FabricColor")
    sample.set_editor_property("texture", texture)
    sample.set_editor_property("sampler_type", ue.MaterialSamplerType.SAMPLERTYPE_COLOR)
    tint = mel.create_material_expression(
        material, ue.MaterialExpressionConstant3Vector, -700, 220)
    tint.set_editor_property("constant", ue.LinearColor(0.115, 0.082, 0.058, 1.0))
    multiply = mel.create_material_expression(
        material, ue.MaterialExpressionMultiply, -360, 80)
    require(mel.connect_material_expressions(sample, "RGB", multiply, "A"),
            "Cannot connect fabric texture")
    require(mel.connect_material_expressions(tint, "", multiply, "B"),
            "Cannot connect fabric tint")
    require(mel.connect_material_property(multiply, "", ue.MaterialProperty.MP_BASE_COLOR),
            "Cannot connect cloth base color")
    roughness = mel.create_material_expression(
        material, ue.MaterialExpressionConstant, -360, 260)
    roughness.set_editor_property("r", 0.94)
    require(mel.connect_material_property(roughness, "", ue.MaterialProperty.MP_ROUGHNESS),
            "Cannot connect cloth roughness")
    mel.recompile_material(material)
    require(ASSET.save_loaded_asset(material, False), "Cannot save cloth material")

    watchman_meshes = (
        f"{DEST}/Aux/character_aux/StaticMeshes/SM_AW_WatchmanCloak.SM_AW_WatchmanCloak",
        f"{DEST}/Aux/character_aux/StaticMeshes/SM_AW_WatchmanMantle.SM_AW_WatchmanMantle",
        f"{DEST}/Aux/character_aux/StaticMeshes/SM_AW_WatchmanHood.SM_AW_WatchmanHood",
        f"{DEST}/Aux/character_aux/StaticMeshes/SM_AW_WatchmanHoodFront.SM_AW_WatchmanHoodFront",
    )
    for path in watchman_meshes:
        mesh = ue.load_asset(path)
        require(isinstance(mesh, ue.StaticMesh), f"Missing watchman mesh: {path}")
        mesh.set_material(0, material)
        require(ASSET.save_loaded_asset(mesh, False), f"Cannot save cloth material assignment: {path}")
    print("CHARACTER_CLOTH_MATERIAL_READY", flush=True)


def verify_assets():
    for path, expected_class in REQUIRED.items():
        asset = ue.load_asset(path)
        require(asset is not None, f"Missing imported asset: {path}")
        require(isinstance(asset, expected_class), f"{path}: {asset.get_class().get_name()} != {expected_class.__name__}")
    for path in TEXTURES:
        asset = ue.load_asset(path)
        require(isinstance(asset, ue.Texture2D), f"Missing imported texture: {path}")

    hunter = ue.load_asset(f"{DEST}/Hunter/hunter/SkeletalMeshes/hunter.hunter")
    reaper = ue.load_asset(f"{DEST}/Reaper/reaper/StaticMeshes/Object_7.Object_7")
    require(hunter.skeleton is not None, "Hunter skeleton is missing")
    require(len(hunter.materials) > 0 and all(slot.material_interface for slot in hunter.materials),
            "Hunter has an empty material slot")
    require(len(reaper.static_materials) > 0 and all(slot.material_interface for slot in reaper.static_materials),
            "Reaper has an empty material slot")


missing = missing_assets()
if not VERIFY_ONLY and (REIMPORT or missing):
    require((SOURCE / "hunter.glb").is_file(), f"Character source root is wrong: {SOURCE}")
    require((SOURCE / "reaper.glb").is_file(), f"Character source root is wrong: {SOURCE}")
    require((SOURCE / "tripo-watchkeeper.glb").is_file(), f"Character source root is wrong: {SOURCE}")
    require((SOURCE / "tripo-ash-wraith.fbx").is_file(), f"Character source root is wrong: {SOURCE}")
    require(AUX_SOURCE.is_file(), f"Missing generated auxiliary GLB: {AUX_SOURCE}")
    require(GAIT_SOURCE.is_file(), f"Missing baked Hunter gait GLB: {GAIT_SOURCE}")
    print(f"CHARACTER_IMPORT missing={len(missing)} reimport={REIMPORT}", flush=True)
    import_file(SOURCE / "hunter.glb", f"{DEST}/Hunter")
    import_file(SOURCE / "reaper.glb", f"{DEST}/Reaper")
    import_file(SOURCE / "tripo-watchkeeper.glb", f"{DEST}/TripoWatchkeeper")
    import_file(SOURCE / "tripo-ash-wraith.fbx", f"{DEST}/TripoAshWraith")
    import_file(AUX_SOURCE, f"{DEST}/Aux")
    import_file(GAIT_SOURCE, f"{DEST}/HunterGait")
    for texture in (
        "fabric_color.jpg",
        "fabric_normal.jpg",
        "fabric_rough.jpg",
        "leather_color.jpg",
        "leather_normal.jpg",
        "leather_rough.jpg",
    ):
        import_file(SOURCE / texture, f"{DEST}/Textures")

ensure_watchman_cloth_material()
link_hunter_gait_skeleton()
disable_character_nanite()
verify_assets()
print(
    f"CHARACTERS_OK {DEST}: original hunter, reaper, Tripo fallback, aux watchman/wraith, textures"
    + (" (verify only)" if VERIFY_ONLY else ""),
    flush=True,
)
