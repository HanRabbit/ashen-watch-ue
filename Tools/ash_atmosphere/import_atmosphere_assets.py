"""Import only /Game/ThreePlayable/Atmosphere assets.

Run (does not load or save a map):
  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript \
    -script=Tools/ash_atmosphere/import_atmosphere_assets.py -unattended -NullRHI
"""
from __future__ import annotations

import json
import os
from pathlib import Path

import unreal as ue

ROOT = Path(__file__).resolve().parent
GENERATED = ROOT / "generated"
DEST = "/Game/ThreePlayable/Atmosphere"
AUDIO_DEST = DEST + "/Audio"
TEXTURE_DEST = DEST + "/Textures"
MATERIAL_DEST = DEST + "/Materials"
EXPECTED_LOOPS = {
    "AMB_Wind", "AMB_Fire", "AMB_Chapel", "AMB_Tension",
    "AMB_GreyDrone", "AMB_WraithScrape",
}
EXPECTED_CUES = {
    "SFX_Pickup", "SFX_Deny", "SFX_Repair", "SFX_Door", "SFX_Gate", "SFX_Bolt",
    "SFX_Pour", "SFX_Light", "SFX_Snuff", "SFX_Eat", "SFX_Chest", "SFX_DuskWarn",
    "SFX_Ring", "SFX_Bell", "SFX_GreyAlert", "SFX_GreyWindup", "SFX_GreyStrike",
    "SFX_WraithAlert", "SFX_WraithWindup", "SFX_WraithStrike", "SFX_Recoil",
    "SFX_Bang", "SFX_DoorBurst", "SFX_Hurt", "SFX_WindChain_Rattle",
    "SFX_WindChain_Gust", "SFX_WindChain_Hook",
    "SFX_Footstep_Stone_01", "SFX_Footstep_Stone_02", "SFX_Footstep_Stone_03",
    "SFX_Footstep_Wood_01", "SFX_Footstep_Wood_02", "SFX_Footstep_Wood_03",
    "SFX_Footstep_Mud_01", "SFX_Footstep_Mud_02", "SFX_Footstep_Mud_03",
}

EDITOR = ue.EditorAssetLibrary
ASSET_TOOLS = ue.AssetToolsHelpers.get_asset_tools()


def require(condition: bool, message: str) -> None:
    if not condition:
        raise RuntimeError(message)


def import_file(src: Path, dest: str, name: str) -> str:
    task = ue.AssetImportTask()
    task.set_editor_property("filename", str(src))
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    ASSET_TOOLS.import_asset_tasks([task])
    paths = [str(p) for p in task.get_editor_property("imported_object_paths")]
    require(bool(paths), f"import returned no object path: {name}")
    return paths[0]


def make_star_material() -> None:
    path = MATERIAL_DEST + "/M_AshAtmosphereStarDome"
    if EDITOR.does_asset_exist(path):
        require(EDITOR.delete_asset(path), f"could not replace {path}")
    material = ASSET_TOOLS.create_asset(
        "M_AshAtmosphereStarDome", MATERIAL_DEST, ue.Material, ue.MaterialFactoryNew())
    require(isinstance(material, ue.Material), "failed to create star-dome material")
    material.set_editor_property("blend_mode", ue.BlendMode.BLEND_ADDITIVE)
    material.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("disable_depth_test", False)

    texture = ue.load_asset(TEXTURE_DEST + "/T_AshAtmosphereStars")
    require(isinstance(texture, ue.Texture2D), "star texture did not import as Texture2D")

    sample = ue.MaterialEditingLibrary.create_material_expression(
        material, ue.MaterialExpressionTextureSampleParameter2D, -520, -40)
    sample.set_editor_property("parameter_name", "Stars")
    sample.set_editor_property("texture", texture)
    sample.set_editor_property("sampler_type", ue.MaterialSamplerType.SAMPLERTYPE_COLOR)

    intensity = ue.MaterialEditingLibrary.create_material_expression(
        material, ue.MaterialExpressionScalarParameter, -520, 220)
    intensity.set_editor_property("parameter_name", "StarIntensity")
    intensity.set_editor_property("default_value", 0.0)

    color_mul = ue.MaterialEditingLibrary.create_material_expression(
        material, ue.MaterialExpressionMultiply, -220, -20)
    alpha_mul = ue.MaterialEditingLibrary.create_material_expression(
        material, ue.MaterialExpressionMultiply, -220, 180)

    require(ue.MaterialEditingLibrary.connect_material_expressions(sample, "RGB", color_mul, "A"),
            "failed to connect star RGB")
    require(ue.MaterialEditingLibrary.connect_material_expressions(intensity, "", color_mul, "B"),
            "failed to connect StarIntensity to RGB")
    require(ue.MaterialEditingLibrary.connect_material_expressions(sample, "A", alpha_mul, "A"),
            "failed to connect star alpha")
    require(ue.MaterialEditingLibrary.connect_material_expressions(intensity, "", alpha_mul, "B"),
            "failed to connect StarIntensity to alpha")
    require(ue.MaterialEditingLibrary.connect_material_property(
        color_mul, "", ue.MaterialProperty.MP_EMISSIVE_COLOR), "failed to connect emissive")
    require(ue.MaterialEditingLibrary.connect_material_property(
        alpha_mul, "", ue.MaterialProperty.MP_OPACITY), "failed to connect opacity")
    errors = ue.MaterialEditingLibrary.recompile_material(material)
    require(not errors, "star material compilation errors: " + "; ".join(str(e) for e in errors))
    require(EDITOR.save_loaded_asset(material, False), "failed to save star material")
    ue.log("ASH_ATMOSPHERE_MATERIAL_OK " + path)


def create_textured_material(
    name: str,
    texture_name: str,
    blend_mode,
    *,
    need_intensity: bool,
    need_tint: bool = True) -> None:
    path = MATERIAL_DEST + "/" + name
    if EDITOR.does_asset_exist(path):
        require(EDITOR.delete_asset(path), f"could not replace {path}")
    material = ASSET_TOOLS.create_asset(name, MATERIAL_DEST, ue.Material, ue.MaterialFactoryNew())
    require(isinstance(material, ue.Material), f"failed to create {name}")
    material.set_editor_property("blend_mode", blend_mode)
    material.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("disable_depth_test", False)
    material.set_editor_property("used_with_instanced_static_meshes", True)

    texture = ue.load_asset(TEXTURE_DEST + "/" + texture_name)
    require(isinstance(texture, ue.Texture2D), f"{texture_name} is not Texture2D")
    sample = ue.MaterialEditingLibrary.create_material_expression(
        material, ue.MaterialExpressionTextureSample, -560, -40)
    sample.set_editor_property("texture", texture)
    sample.set_editor_property("sampler_type", ue.MaterialSamplerType.SAMPLERTYPE_MASKS)

    color_expr = sample
    if need_tint:
        tint = ue.MaterialEditingLibrary.create_material_expression(
            material, ue.MaterialExpressionVectorParameter, -560, 180)
        tint.set_editor_property("parameter_name", "Tint")
        tint.set_editor_property("default_value", ue.LinearColor(1.0, 1.0, 1.0, 1.0))
        tint_mul = ue.MaterialEditingLibrary.create_material_expression(
            material, ue.MaterialExpressionMultiply, -320, 20)
        require(ue.MaterialEditingLibrary.connect_material_expressions(color_expr, "RGB", tint_mul, "A"),
                f"{name}: failed to connect texture RGB")
        require(ue.MaterialEditingLibrary.connect_material_expressions(tint, "", tint_mul, "B"),
                f"{name}: failed to connect Tint")
        color_expr = tint_mul

    if need_intensity:
        intensity = ue.MaterialEditingLibrary.create_material_expression(
            material, ue.MaterialExpressionScalarParameter, -320, 210)
        intensity.set_editor_property("parameter_name", "Intensity")
        intensity.set_editor_property("default_value", 1.0)
        intensity_mul = ue.MaterialEditingLibrary.create_material_expression(
            material, ue.MaterialExpressionMultiply, -100, 40)
        require(ue.MaterialEditingLibrary.connect_material_expressions(color_expr, "", intensity_mul, "A"),
                f"{name}: failed to connect color")
        require(ue.MaterialEditingLibrary.connect_material_expressions(intensity, "", intensity_mul, "B"),
                f"{name}: failed to connect Intensity")
        color_expr = intensity_mul

    opacity = ue.MaterialEditingLibrary.create_material_expression(
        material, ue.MaterialExpressionScalarParameter, -320, 400)
    opacity.set_editor_property("parameter_name", "Opacity")
    opacity.set_editor_property("default_value", 1.0)
    alpha_mul = ue.MaterialEditingLibrary.create_material_expression(
        material, ue.MaterialExpressionMultiply, -100, 300)
    require(ue.MaterialEditingLibrary.connect_material_expressions(sample, "A", alpha_mul, "A"),
            f"{name}: failed to connect texture alpha")
    require(ue.MaterialEditingLibrary.connect_material_expressions(opacity, "", alpha_mul, "B"),
            f"{name}: failed to connect Opacity")
    require(ue.MaterialEditingLibrary.connect_material_property(
        color_expr, "", ue.MaterialProperty.MP_EMISSIVE_COLOR), f"{name}: failed to connect emissive")
    require(ue.MaterialEditingLibrary.connect_material_property(
        alpha_mul, "", ue.MaterialProperty.MP_OPACITY), f"{name}: failed to connect opacity")
    require(bool(material.get_editor_property("used_with_instanced_static_meshes")),
            f"{name}: InstancedStaticMeshes usage flag did not stick")
    errors = ue.MaterialEditingLibrary.recompile_material(material)
    require(not errors, f"{name} compilation errors: " + "; ".join(str(e) for e in errors))
    require(EDITOR.save_loaded_asset(material, False), f"failed to save {name}")
    ue.log("ASH_ATMOSPHERE_MATERIAL_OK " + path + " instanced=True")


def make_vfx_materials() -> None:
    create_textured_material(
        "M_AshAtmosphereFlame", "T_AshAtmosphereFlame",
        ue.BlendMode.BLEND_TRANSLUCENT, need_intensity=True, need_tint=True)
    create_textured_material(
        "M_AshAtmosphereSmoke", "T_AshAtmosphereSmoke",
        ue.BlendMode.BLEND_TRANSLUCENT, need_intensity=False, need_tint=True)
    create_textured_material(
        "M_AshAtmosphereGlow", "T_AshAtmosphereGlow",
        ue.BlendMode.BLEND_ADDITIVE, need_intensity=True, need_tint=True)


def main() -> None:
    manifest_path = GENERATED / "manifest.json"
    require(manifest_path.is_file(), f"missing generated manifest: {manifest_path}")
    manifest = json.loads(manifest_path.read_text())
    require(set(manifest.get("loops", [])) == EXPECTED_LOOPS, "loop manifest is incomplete")

    audio_names = set(manifest.get("audio", {}).keys())
    require(EXPECTED_LOOPS | EXPECTED_CUES <= audio_names, "audio manifest is incompatible with C++ cue map")

    imported = 0
    for name in sorted(EXPECTED_LOOPS | EXPECTED_CUES):
        src = GENERATED / "Audio" / f"{name}.wav"
        require(src.is_file(), f"missing generated wave {src}")
        path = import_file(src, AUDIO_DEST, name)
        sound = ue.load_asset(path)
        require(isinstance(sound, ue.SoundWave), f"{name} is not a SoundWave")
        if name in EXPECTED_LOOPS:
            sound.set_editor_property("looping", True)
        sound.set_editor_property("compression_quality", 90)
        require(EDITOR.save_loaded_asset(sound, False), f"failed to save {name}")
        imported += 1

    texture_names = [
        "T_AshAtmosphereStars",
        "T_AshAtmosphereSmoke",
        "T_AshAtmosphereGlow",
        "T_AshAtmosphereFlame",
    ]
    for texture_name in texture_names:
        texture_path = import_file(
            GENERATED / "Textures" / f"{texture_name}.png",
            TEXTURE_DEST, texture_name)
        texture = ue.load_asset(texture_path)
        require(isinstance(texture, ue.Texture2D), f"{texture_name} did not import as Texture2D")
        texture.set_editor_property("srgb", True)
        texture.set_editor_property("never_stream", True)
        if texture_name == "T_AshAtmosphereStars":
            texture.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_DEFAULT)
            texture.set_editor_property("lod_group", ue.TextureGroup.TEXTUREGROUP_WORLD)
        else:
            texture.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_MASKS)
            texture.set_editor_property("lod_group", ue.TextureGroup.TEXTUREGROUP_WORLD)
        require(EDITOR.save_loaded_asset(texture, False), f"failed to save {texture_name}")

    make_star_material()
    make_vfx_materials()
    require(EDITOR.does_asset_exist(AUDIO_DEST + "/AMB_Wind"), "wind asset missing after import")
    for material_name in (
        "M_AshAtmosphereStarDome", "M_AshAtmosphereFlame",
        "M_AshAtmosphereSmoke", "M_AshAtmosphereGlow"):
        material_path = MATERIAL_DEST + "/" + material_name
        require(EDITOR.does_asset_exist(material_path), f"{material_name} missing after import")
        if material_name != "M_AshAtmosphereStarDome":
            material = ue.load_asset(material_path)
            require(isinstance(material, ue.Material), f"{material_name} did not load as Material")
            require(bool(material.get_editor_property("used_with_instanced_static_meshes")),
                    f"{material_name}: readback has no InstancedStaticMeshes usage flag")
            ue.log("ASH_ATMOSPHERE_INSTANCED_USAGE_OK " + material_name)
    ue.log(f"ASH_ATMOSPHERE_IMPORT_OK audio={imported} texture={len(texture_names)} material=4 instanced=3")


if __name__ == "__main__":
    main()
