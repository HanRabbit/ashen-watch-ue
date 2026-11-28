"""Import and verify the live-exported Web watchman outfit.

Run only after coordinating the project commandlet slot:
  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript \
    -script=Tools/ue/import_watchman_outfit.py -unattended -NullRHI

Optional:
  AW_WATCHMAN_OUTFIT_REIMPORT=1
  AW_WATCHMAN_OUTFIT_REBUILD_MATERIALS=1
  AW_WATCHMAN_OUTFIT_VERIFY=1

The script never loads or saves a map. It writes only:
  /Game/ThreePlayable/Characters/WatchmanOutfit
and Saved/WatchmanOutfitImport.json.
"""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path

import unreal as ue

DEST = "/Game/ThreePlayable/Characters/WatchmanOutfit"
MESH_DEST = f"{DEST}/StaticMeshes"
MATERIAL_DEST = f"{DEST}/Materials"
TEXTURE_DEST = f"{DEST}/Textures"
LINEAR_ROUGH_PATH = f"{TEXTURE_DEST}/T_AW_WatchmanClothRoughLinear"
STAGING = f"{DEST}/Import"
PROJECT = Path(ue.Paths.project_dir()).resolve()
SOURCE = PROJECT / "SourceArt/characters/watchman_outfit"
MANIFEST = SOURCE / "watchman_outfit.json"
REIMPORT = os.environ.get("AW_WATCHMAN_OUTFIT_REIMPORT") == "1"
REBUILD_MATERIALS = os.environ.get("AW_WATCHMAN_OUTFIT_REBUILD_MATERIALS") == "1"
VERIFY_ONLY = os.environ.get("AW_WATCHMAN_OUTFIT_VERIFY") == "1"

ASSET = ue.EditorAssetLibrary
ASSET_TOOLS = ue.AssetToolsHelpers.get_asset_tools()
MEL = ue.MaterialEditingLibrary

EXPECTED = {
    "hood": {
        "file": "SM_AW_WatchmanHoodRuntime.glb",
        "mesh": f"{MESH_DEST}/SM_AW_WatchmanHoodRuntime.SM_AW_WatchmanHoodRuntime",
        "triangles": 1400,
        "materials": ["cloth", "void"],
    },
    "mantle": {
        "file": "SM_AW_WatchmanMantleRuntime.glb",
        "mesh": f"{MESH_DEST}/SM_AW_WatchmanMantleRuntime.SM_AW_WatchmanMantleRuntime",
        "triangles": 576,
        "materials": ["cloth", "leather"],
    },
    "cloak": {
        "file": "SM_AW_WatchmanCloakRuntime.glb",
        "mesh": f"{MESH_DEST}/SM_AW_WatchmanCloakRuntime.SM_AW_WatchmanCloakRuntime",
        "triangles": 1408,
        "materials": ["cloth"],
    },
}

MATERIALS = {
    "cloth": f"{MATERIAL_DEST}/M_AW_WatchmanClothRuntime.M_AW_WatchmanClothRuntime",
    "leather": f"{MATERIAL_DEST}/M_AW_WatchmanLeatherRuntime.M_AW_WatchmanLeatherRuntime",
    "void": f"{MATERIAL_DEST}/M_AW_WatchmanVoidRuntime.M_AW_WatchmanVoidRuntime",
}


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def digest(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def load_manifest():
    require(MANIFEST.is_file(), f"Missing source manifest: {MANIFEST}")
    data = json.loads(MANIFEST.read_text(encoding="utf-8"))
    require(data.get("schema") == 1, "Unsupported outfit manifest schema")
    commit = str(data.get("source", {}).get("commit", ""))
    require(len(commit) >= 12, "Outfit manifest has no source commit")
    require(data.get("source", {}).get("cleanForOutfit") is True, "Outfit source was not clean")
    for key, expected in EXPECTED.items():
        record = data["assets"][key]
        source = SOURCE / expected["file"]
        require(source.is_file(), f"Missing exported GLB: {source}")
        require(record["file"] == expected["file"], f"Manifest filename mismatch for {key}")
        require(int(record["bytes"]) == source.stat().st_size, f"Byte size drift for {source.name}")
        require(record["sha256"] == digest(source), f"SHA-256 drift for {source.name}")
        require(int(record["triangles"]) == expected["triangles"], f"Triangle count mismatch for {key}")
        require(record["materialSlots"] == expected["materials"], f"Material slot order mismatch for {key}")
    return data


def enum_member(type_name, names, fallback):
    enum_type = getattr(ue, type_name, None)
    if enum_type is None:
        for name in names:
            value = getattr(ue, name, None)
            if value is not None:
                return value
        return fallback
    for name in names:
        value = getattr(enum_type, name, None)
        if value is not None:
            return value
    return fallback


def custom_output_type(components: int):
    return enum_member(
        "CustomMaterialOutputType",
        (f"CMOT_FLOAT{components}", f"CMOT_Float{components}"),
        max(0, components - 1),
    )


def sampler_type(kind: str):
    names = {
        "color": ("SAMPLERTYPE_COLOR", "SAMPLERTYPE_Color"),
        "normal": ("SAMPLERTYPE_NORMAL", "SAMPLERTYPE_Normal"),
        "masks": ("SAMPLERTYPE_MASKS", "SAMPLERTYPE_Masks"),
    }[kind]
    return enum_member("MaterialSamplerType", names, 0)


def material_property(name: str):
    return getattr(ue.MaterialProperty, name)


def expression(material, expression_class, x: int, y: int, **properties):
    node = MEL.create_material_expression(material, expression_class, x, y)
    require(node is not None, f"Cannot create {expression_class.__name__}")
    for name, value in properties.items():
        node.set_editor_property(name, value)
    return node


def connect(source, source_output: str, target, target_input: str, aliases=()):
    candidates = [target_input, *aliases]
    for candidate in candidates:
        try:
            if MEL.connect_material_expressions(source, source_output, target, candidate):
                return
        except Exception:
            pass
    raise RuntimeError(f"Cannot connect {source.get_name()}:{source_output} to {target.get_name()}:{candidates}")


def connect_custom(source, target, target_input: str):
    """MaterialExpressionCustom inputs use the source expression's default output."""
    connect(source, "", target, target_input)


def connect_property(source, source_output: str, property_name: str):
    prop = material_property(property_name)
    require(MEL.connect_material_property(source, source_output, prop),
            f"Cannot connect {source.get_name()} to {property_name}")


def scalar_parameter(material, name: str, default: float, x: int, y: int):
    return expression(
        material,
        ue.MaterialExpressionScalarParameter,
        x,
        y,
        parameter_name=name,
        default_value=default,
    )


def vector_parameter(material, name: str, linear_rgb, x: int, y: int):
    return expression(
        material,
        ue.MaterialExpressionVectorParameter,
        x,
        y,
        parameter_name=name,
        default_value=ue.LinearColor(linear_rgb[0], linear_rgb[1], linear_rgb[2], 1.0),
    )


def constant3(material, linear_rgb, x: int, y: int):
    return expression(
        material,
        ue.MaterialExpressionConstant3Vector,
        x,
        y,
        constant=ue.LinearColor(linear_rgb[0], linear_rgb[1], linear_rgb[2], 1.0),
    )


def custom(material, description: str, input_names, code: str, components: int = 3, x: int = 0, y: int = 0):
    node = expression(material, ue.MaterialExpressionCustom, x, y)
    inputs = []
    for name in input_names:
        custom_input = ue.CustomInput()
        custom_input.set_editor_property("input_name", name)
        inputs.append(custom_input)
    node.set_editor_property("inputs", inputs)
    node.set_editor_property("output_type", custom_output_type(components))
    node.set_editor_property("description", description)
    node.set_editor_property("code", code)
    return node


def create_material(name: str):
    path = f"{MATERIAL_DEST}/{name}"
    if ASSET.does_asset_exist(path):
        require(ASSET.delete_asset(path), f"Cannot replace stale material: {path}")
    material = ASSET_TOOLS.create_asset(name, MATERIAL_DEST, ue.Material, ue.MaterialFactoryNew())
    require(isinstance(material, ue.Material), f"Cannot create material: {path}")
    return material


def compile_and_save(material, label: str):
    errors = MEL.recompile_material(material)
    require(not errors, f"{label}: " + "; ".join(str(error) for error in errors))
    require(ASSET.save_loaded_asset(material, False), f"Cannot save material: {label}")


# CustomExpression bodies cannot contain free-function definitions on Metal;
# local struct methods are supported by the existing UE material path.
NOISE_HLSL = r"""
struct FAWClothNoise
{
    float cwHash(float3 p)
    {
        p = frac(p * 0.3183099 + float3(0.1, 0.2, 0.3));
        p *= 17.0;
        return frac(p.x * p.y * p.z * (p.x + p.y + p.z));
    }

    float cwNoise(float3 p)
    {
        float3 i = floor(p);
        float3 f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(
            lerp(
                lerp(cwHash(i), cwHash(i + float3(1, 0, 0)), f.x),
                lerp(cwHash(i + float3(0, 1, 0)), cwHash(i + float3(1, 1, 0)), f.x), f.y),
            lerp(
                lerp(cwHash(i + float3(0, 0, 1)), cwHash(i + float3(1, 0, 1)), f.x),
                lerp(cwHash(i + float3(0, 1, 1)), cwHash(i + float3(1, 1, 1)), f.x), f.y),
            f.z);
    }
};
FAWClothNoise AWNoise;
"""


def build_cloth_material(manifest):
    cloth = manifest["materials"]["cloth"]
    linear = cloth["colorLinear"]
    material = create_material("M_AW_WatchmanClothRuntime")
    material.set_editor_property("two_sided", True)

    base_texture = ue.load_asset("/Game/ThreePlayable/Characters/Textures/fabric_color.fabric_color")
    normal_texture = ue.load_asset("/Game/ThreePlayable/Characters/Textures/fabric_normal.fabric_normal")
    rough_source = ue.load_asset("/Game/ThreePlayable/Characters/Textures/fabric_rough.fabric_rough")
    require(isinstance(base_texture, ue.Texture2D), "Missing fabric_color texture")
    require(isinstance(normal_texture, ue.Texture2D), "Missing fabric_normal texture")
    require(isinstance(rough_source, ue.Texture2D), "Missing fabric_rough texture")

    # The source map is linear data in the Web renderer (`NoColorSpace`). The
    # Interchange copy is tagged sRGB, so make a dedicated linear copy instead of
    # treating sRGB-decoded display values as roughness.
    if not ASSET.does_directory_exist(TEXTURE_DEST):
        require(ASSET.make_directory(TEXTURE_DEST), f"Cannot create {TEXTURE_DEST}")
    if ASSET.does_asset_exist(LINEAR_ROUGH_PATH):
        require(ASSET.delete_asset(LINEAR_ROUGH_PATH), f"Cannot replace {LINEAR_ROUGH_PATH}")
    require(ASSET.duplicate_asset(rough_source.get_path_name(), LINEAR_ROUGH_PATH) is not None,
            "Cannot duplicate linear roughness texture")
    rough_texture = ue.load_asset(LINEAR_ROUGH_PATH)
    require(isinstance(rough_texture, ue.Texture2D), "Linear roughness copy is not Texture2D")
    rough_texture.set_editor_property("srgb", False)
    rough_texture.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_MASKS)
    rough_texture.set_editor_property("lod_group", ue.TextureGroup.TEXTUREGROUP_CHARACTER)
    rough_texture.set_editor_property("never_stream", True)
    require(ASSET.save_loaded_asset(rough_texture, False), "Cannot save linear roughness texture")

    uv = expression(material, ue.MaterialExpressionTextureCoordinate, -1550, -200, coordinate_index=0)
    uv.set_editor_property("u_tiling", 2.5)
    uv.set_editor_property("v_tiling", 2.5)

    color_sample = expression(
        material,
        ue.MaterialExpressionTextureSampleParameter2D,
        -1280,
        -380,
        parameter_name="FabricColor",
        texture=base_texture,
        sampler_type=sampler_type("color"),
    )
    connect(uv, "", color_sample, "UVs", ("Coordinates",))

    tint = vector_parameter(material, "ClothTint", linear, -1280, -140)
    diffuse = expression(material, ue.MaterialExpressionMultiply, -950, -330)
    connect(color_sample, "RGB", diffuse, "A")
    connect(tint, "", diffuse, "B")

    local_position = expression(material, ue.MaterialExpressionLocalPosition, -1280, 90)
    weather_color = custom(
        material,
        "AW watchman cloth weathering (Three source)",
        ("AW_BASE", "AW_LP"),
        NOISE_HLSL + r"""
float3 W = float3(AW_LP.y, AW_LP.z, -AW_LP.x) * 0.01;
float wn = AWNoise.cwNoise(W * 8.0);
float wn2 = AWNoise.cwNoise(W * 22.0 + 3.1);
float3 c = AW_BASE;
c *= 0.66 + 0.68 * AWNoise.cwNoise(W * 5.0 + 1.3);
c *= 0.8 + 0.4 * AWNoise.cwNoise(W * 13.0 + 5.7);
float mudH = 1.0 - smoothstep(-0.46, -0.12, W.y);
float mud = mudH * smoothstep(0.35, 0.72, wn);
c = lerp(c, float3(0.023, 0.019, 0.014), mud * 0.7);
float fray = mudH * smoothstep(0.62, 0.9, wn2);
c = lerp(c, float3(0.16, 0.12, 0.08), fray * 0.4);
return c;
""",
        3,
        -650,
        -260,
    )
    connect_custom(diffuse, weather_color, "AW_BASE")
    connect_custom(local_position, weather_color, "AW_LP")

    normal_sample = expression(
        material,
        ue.MaterialExpressionTextureSampleParameter2D,
        -1280,
        390,
        parameter_name="FabricNormal",
        texture=normal_texture,
        sampler_type=sampler_type("normal"),
    )
    connect(uv, "", normal_sample, "UVs", ("Coordinates",))
    normal_scaled = custom(
        material,
        "AW watchman normal scale 0.48",
        ("AW_NORMAL",),
        r"""
// UE normal samples are already unpacked to tangent-space -1..1, and
// MP_NORMAL expects the same range. Do not apply the Web texture encode again.
float3 n = AW_NORMAL;
n.xy *= 0.48;
return normalize(n);
""",
        3,
        -650,
        390,
    )
    connect_custom(normal_sample, normal_scaled, "AW_NORMAL")

    rough_sample = expression(
        material,
        ue.MaterialExpressionTextureSampleParameter2D,
        -1280,
        720,
        parameter_name="FabricRoughness",
        texture=rough_texture,
        sampler_type=sampler_type("masks"),
    )
    connect(uv, "", rough_sample, "UVs", ("Coordinates",))
    rough_mask = expression(material, ue.MaterialExpressionComponentMask, -950, 720, r=False, g=True, b=False, a=False)
    connect(rough_sample, "RGB", rough_mask, "Input", ("",))
    rough_scale = scalar_parameter(material, "RoughnessScale", cloth["roughness"], -950, 900)
    rough_scaled = expression(material, ue.MaterialExpressionMultiply, -650, 760)
    connect(rough_mask, "", rough_scaled, "A")
    connect(rough_scale, "", rough_scaled, "B")

    rough_weather = custom(
        material,
        "AW watchman cloth wear roughness",
        ("AW_ROUGH", "AW_LP"),
        NOISE_HLSL + r"""
float3 W = float3(AW_LP.y, AW_LP.z, -AW_LP.x) * 0.01;
float wn2 = AWNoise.cwNoise(W * 22.0 + 3.1);
float wear = smoothstep(0.12, 0.34, W.y) * smoothstep(0.4, 0.78, wn2);
return clamp(AW_ROUGH * (1.0 - 0.2 * wear), 0.84, 1.0);
""",
        1,
        -350,
        760,
    )
    connect_custom(rough_scaled, rough_weather, "AW_ROUGH")
    connect_custom(local_position, rough_weather, "AW_LP")

    time = scalar_parameter(material, "CloakTime", 0.0, -1280, 1120)
    sway = scalar_parameter(material, "CloakSway", 0.12, -1280, 1300)
    wpo = custom(
        material,
        "AW watchman hem flutter (Web vertex shader)",
        ("AW_LP", "AW_TIME", "AW_SWAY"),
        r"""
float3 W = float3(AW_LP.y, AW_LP.z, -AW_LP.x) * 0.01;
float hem = 1.0 - smoothstep(-0.31, -0.08, W.y);
hem *= hem;
float dx = sin(AW_TIME * 3.1 + W.y * 6.0 + W.z * 3.0) * 0.019 * (0.12 + AW_SWAY) * hem;
float dz = cos(AW_TIME * 2.4 + W.x * 5.0) * 0.023 * (0.12 + AW_SWAY) * hem;
return float3(-dz, dx, 0.0) * 100.0;
""",
        3,
        -350,
        1170,
    )
    connect_custom(local_position, wpo, "AW_LP")
    connect_custom(time, wpo, "AW_TIME")
    connect_custom(sway, wpo, "AW_SWAY")

    connect_property(weather_color, "", "MP_BASE_COLOR")
    connect_property(normal_scaled, "", "MP_NORMAL")
    connect_property(rough_weather, "", "MP_ROUGHNESS")
    connect_property(wpo, "", "MP_WORLD_POSITION_OFFSET")
    compile_and_save(material, "M_AW_WatchmanClothRuntime")
    return material


def build_constant_material(name: str, linear_rgb, roughness: float):
    material = create_material(name)
    material.set_editor_property("two_sided", False)
    base = constant3(material, linear_rgb, -420, -220)
    rough = scalar_parameter(material, "Roughness", roughness, -420, 120)
    normal = constant3(material, (0.5, 0.5, 1.0), -420, 360)
    connect_property(base, "", "MP_BASE_COLOR")
    connect_property(normal, "", "MP_NORMAL")
    connect_property(rough, "", "MP_ROUGHNESS")
    compile_and_save(material, name)
    return material


def create_materials(manifest):
    cloth = build_cloth_material(manifest)
    leather_rgb = manifest["materials"]["leather"]["shaderTintTargetLinear"]
    void_rgb = manifest["materials"]["voidFace"]["colorLinear"]
    leather = build_constant_material("M_AW_WatchmanLeatherRuntime", leather_rgb, 0.82)
    void_material = build_constant_material("M_AW_WatchmanVoidRuntime", void_rgb, 1.0)
    return {"cloth": cloth, "leather": leather, "void": void_material}


def import_one(record):
    source = SOURCE / record["file"]
    require(source.is_file(), f"Missing source GLB: {source}")
    task = ue.AssetImportTask()
    task.filename = str(source)
    task.destination_path = STAGING
    task.automated = True
    task.replace_existing = True
    task.save = True
    ASSET_TOOLS.import_asset_tasks([task])
    meshes = []
    for path in task.imported_object_paths:
        asset = ue.load_asset(str(path))
        if isinstance(asset, ue.StaticMesh):
            meshes.append(asset)
    require(len(meshes) == 1, f"{source.name}: expected one static mesh, got {len(meshes)}")
    return meshes[0]


def flatten_mesh(imported, expected_mesh_path: str):
    if ASSET.does_asset_exist(expected_mesh_path):
        require(ASSET.delete_asset(expected_mesh_path), f"Cannot replace {expected_mesh_path}")
    old_path = imported.get_path_name()
    require(ASSET.rename_asset(old_path, expected_mesh_path), f"Cannot rename {old_path} -> {expected_mesh_path}")
    mesh = ue.load_asset(expected_mesh_path)
    require(isinstance(mesh, ue.StaticMesh), f"Missing renamed static mesh: {expected_mesh_path}")
    return mesh


def disable_nanite(mesh):
    settings = mesh.get_editor_property("nanite_settings")
    if settings.enabled:
        updated = settings.copy()
        updated.enabled = False
        mesh.set_editor_property("nanite_settings", updated)


def import_meshes(manifest):
    meshes = {}
    for key, expected in EXPECTED.items():
        imported = import_one(manifest["assets"][key])
        meshes[key] = flatten_mesh(imported, expected["mesh"])
        disable_nanite(meshes[key])
    return meshes


def assign_materials(meshes, materials):
    assignment = {
        "hood": [materials["cloth"], materials["void"]],
        "mantle": [materials["cloth"], materials["leather"]],
        "cloak": [materials["cloth"]],
    }
    for key, slots in assignment.items():
        mesh = meshes[key]
        for index, material in enumerate(slots):
            mesh.set_material(index, material)
        disable_nanite(mesh)
        require(ASSET.save_loaded_asset(mesh, False), f"Cannot save {key} material slots")


def verify_meshes(manifest):
    results = {}
    for key, expected in EXPECTED.items():
        mesh = ue.load_asset(expected["mesh"])
        require(isinstance(mesh, ue.StaticMesh), f"Missing static mesh: {expected['mesh']}")
        actual = mesh.get_num_triangles(0)
        require(actual == expected["triangles"], f"{key}: triangles {actual} != {expected['triangles']}")
        require(mesh.get_num_lods() >= 1, f"{key}: no LOD0")
        for slot in range(len(expected["materials"])):
            require(mesh.get_material(slot) is not None, f"{key}: empty material slot {slot}")
        results[key] = {"triangles": actual, "materials": len(expected["materials"])}

    rough_linear = ue.load_asset(LINEAR_ROUGH_PATH)
    require(isinstance(rough_linear, ue.Texture2D), f"Missing linear roughness texture: {LINEAR_ROUGH_PATH}")
    require(not bool(rough_linear.get_editor_property("srgb")), "Roughness texture must be linear (sRGB=false)")
    require(rough_linear.get_editor_property("compression_settings") == ue.TextureCompressionSettings.TC_MASKS,
            "Roughness texture must use TC_MASKS")

    for key, path in MATERIALS.items():
        material = ue.load_asset(path)
        require(isinstance(material, ue.Material), f"Missing material: {path}")
        if key == "cloth":
            require(bool(material.get_editor_property("two_sided")), "Cloth material must be two-sided")
            wpo = MEL.get_material_property_input_node(material, material_property("MP_WORLD_POSITION_OFFSET"))
            base = MEL.get_material_property_input_node(material, material_property("MP_BASE_COLOR"))
            require(wpo is not None, "Cloth material is missing WPO flutter")
            require(base is not None, "Cloth material is missing base colour")
    return results


def main():
    manifest = load_manifest()
    expected_meshes = [value["mesh"] for value in EXPECTED.values()]
    missing = [path for path in expected_meshes if not ASSET.does_asset_exist(path)]
    missing_materials = [path for path in MATERIALS.values() if not ASSET.does_asset_exist(path)]

    if not VERIFY_ONLY and (REIMPORT or REBUILD_MATERIALS or missing or missing_materials):
        meshes = import_meshes(manifest) if REIMPORT or missing else {
            key: ue.load_asset(expected["mesh"]) for key, expected in EXPECTED.items()
        }
        materials = create_materials(manifest) if REIMPORT or REBUILD_MATERIALS or missing_materials else {
            key: ue.load_asset(path) for key, path in MATERIALS.items()
        }
        assign_materials(meshes, materials)
    elif VERIFY_ONLY:
        require(not missing, f"Missing meshes during verify: {missing}")
        require(not missing_materials, f"Missing materials during verify: {missing_materials}")

    results = verify_meshes(manifest)
    report = {
        "ok": True,
        "sourceCommit": manifest["source"]["commit"],
        "sourceManifest": str(MANIFEST),
        "verifyOnly": VERIFY_ONLY,
        "reimport": REIMPORT,
        "rebuildMaterials": REBUILD_MATERIALS,
        "destination": DEST,
        "meshes": results,
        "materials": MATERIALS,
        "linearRoughnessTexture": LINEAR_ROUGH_PATH,
    }
    saved = PROJECT / "Saved/WatchmanOutfitImport.json"
    saved.parent.mkdir(parents=True, exist_ok=True)
    saved.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    ue.log("WATCHMAN_OUTFIT_OK " + json.dumps(report, sort_keys=True))


if __name__ == "__main__":
    main()
