"""Rebuild the project-local StormFir master material without the cyan/metal look.

The imported glTF has a cyan BaseColor atlas and a full-red ORM channel:
  * texture_diffuse is the actual leaf/trunk albedo, not the normal map
  * texture_metallic-texture_roughness.R is 1.0 everywhere
  * roughness lives in G, so the generic glTF graph's R-metallic
    interpretation makes the tree a full metal and produces the ice highlight.

This script edits only:
  /Game/ThreePlayable/CinematicDressing/Source/StormFir/.../M_StormFir_Default

It does not touch /InterchangeAssets, the static mesh, maps, runtime code, or
the shared generic importer.  Run with a dedicated commandlet (NullRHI is
sufficient; the material is compiled and saved, no map is opened):

  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript \
    -script=Tools/cinematic_forest/fix_storm_fir_material.py \
    -unattended -NullRHI -NoSourceControl

The BaseColor texture remains the authored 2048px leaf image.  Its cyan mask
is used only to split needles from bark; luminance supplies the high-frequency
texture detail.  Normal is still sampled as a normal map.  Metallic is a
constant zero and roughness is based on ORM.G, raised for needles.
"""
from __future__ import annotations

import json
from pathlib import Path

import unreal as ue

ROOT = Path(ue.Paths.project_dir()).resolve()
MESH = "/Game/ThreePlayable/CinematicDressing/SM_StormFir.SM_StormFir"
MODEL = "/Game/ThreePlayable/CinematicDressing/Source/StormFir/StormFir/Materials/model.model"
MI = "/Game/ThreePlayable/CinematicDressing/Source/StormFir/StormFir/Materials/MI_StormFir_Default.MI_StormFir_Default"
BASE = "/Game/ThreePlayable/CinematicDressing/Source/StormFir/StormFir/Materials/M_StormFir_Default.M_StormFir_Default"
TEX_BASE = "/Game/ThreePlayable/CinematicDressing/Source/StormFir/StormFir/Textures/texture_diffuse.texture_diffuse"
TEX_NORMAL = "/Game/ThreePlayable/CinematicDressing/Source/StormFir/StormFir/Textures/texture_normal.texture_normal"
TEX_MR = "/Game/ThreePlayable/CinematicDressing/Source/StormFir/StormFir/Textures/texture_metallic-texture_roughness.texture_metallic-texture_roughness"
SHARED_BASE = "/InterchangeAssets/gltf/M_Default.M_Default"
REPORT = ROOT / "Tools/cinematic_forest/material-fix-report.json"

ASSET = ue.EditorAssetLibrary
MEL = ue.MaterialEditingLibrary

BASE_HLSL = r"""
float3 c = BASE;
float lum = dot(c, float3(0.2126, 0.7152, 0.0722));
float detail = saturate((lum - 0.10) / 0.58);
float cyan = c.b - c.r;
float needle = smoothstep(0.015, 0.11, cyan);

// Keep the photographed leaf/trunk grain in the luminance term, but replace
// the cyan albedo with a wet, dark conifer palette.  The small green/blue
// separation is deliberate: it stays green, never cyan or ice blue.
float grain = 0.42 + 1.15 * detail;
float3 needleDark = float3(0.004, 0.010, 0.006);
float3 needleLit  = float3(0.022, 0.052, 0.032);
float3 barkDark   = float3(0.035, 0.029, 0.024);
float3 barkLit    = float3(0.105, 0.085, 0.068);
float3 needleCol = lerp(needleDark, needleLit, detail) * grain;
float3 barkCol = lerp(barkDark, barkLit, detail) * (0.70 + 0.60 * detail);
return lerp(barkCol, needleCol, needle);
"""

ROUGH_HLSL = r"""
float cyan = BASE.b - BASE.r;
float needle = smoothstep(0.015, 0.11, cyan);
// ORM.G is the only valid roughness channel in this asset.  Keep trunk
// variation, but force the needle canopy matte enough to suppress white glare.
return clamp(lerp(ROUGH, 0.92, needle), 0.82, 0.98);
"""


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def load(path, expected_type, label):
    obj = ASSET.load_asset(path)
    require(isinstance(obj, expected_type), f"{label}: expected {expected_type.__name__}, got {obj}")
    return obj


def expression(material, cls, x, y, **props):
    node = MEL.create_material_expression(material, cls, x, y)
    require(node is not None, f"Cannot create {cls.__name__}")
    for key, value in props.items():
        node.set_editor_property(key, value)
    return node


def connect(source, source_output, target, target_input, aliases=()):
    candidates = [target_input, *aliases]
    for candidate in candidates:
        try:
            if MEL.connect_material_expressions(source, source_output, target, candidate):
                return
        except Exception:
            pass
    raise RuntimeError(
        f"Cannot connect {source.get_class().get_name()}:{source_output} "
        f"to {target.get_class().get_name()}:{candidates}"
    )


def connect_property(source, source_output, prop, label):
    for candidate in (source_output, "", "RGB", "RGBA", "R", "G", "B", "A"):
        try:
            if MEL.connect_material_property(source, candidate, prop):
                return
        except Exception:
            pass
    raise RuntimeError(f"Cannot connect {label} to {prop}")


def make_custom(material, description, inputs, code, components, x, y):
    node = expression(material, ue.MaterialExpressionCustom, x, y)
    pins = []
    for name in inputs:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    node.set_editor_property("inputs", pins)
    node.set_editor_property("output_type", getattr(ue.CustomMaterialOutputType, f"CMOT_FLOAT{components}"))
    node.set_editor_property("description", description)
    node.set_editor_property("code", code)
    return node


def texture_sample(material, parameter_name, texture, sampler_type, x, y):
    return expression(
        material,
        ue.MaterialExpressionTextureSampleParameter2D,
        x,
        y,
        parameter_name=parameter_name,
        texture=texture,
        sampler_type=sampler_type,
    )


def material_property_input(material, property_name):
    return MEL.get_material_property_input_node(material, getattr(ue.MaterialProperty, property_name))


def texture_for(model, name):
    texture = MEL.get_material_instance_texture_parameter_value(model, name)
    require(isinstance(texture, ue.Texture2D), f"Missing {name} on {MODEL}")
    return texture


def verify_graph(material):
    expressions = list(MEL.get_material_expressions(material))
    names = {node.get_class().get_name() for node in expressions}
    require("MaterialExpressionCustom" in names, "Recolor/roughness custom nodes missing")
    require("MaterialExpressionTextureSampleParameter2D" in names, "Texture sample parameters missing")
    require("MaterialExpressionConstant" in names, "Metallic/specular constants missing")

    base = material_property_input(material, "MP_BASE_COLOR")
    require(base is not None and base.get_class().get_name() == "MaterialExpressionCustom",
            "BaseColor is not connected to the recolor custom node")
    normal = material_property_input(material, "MP_NORMAL")
    require(normal is not None and normal.get_class().get_name() == "MaterialExpressionTextureSampleParameter2D",
            "Normal is not connected to the authored normal sample")
    rough = material_property_input(material, "MP_ROUGHNESS")
    require(rough is not None and rough.get_class().get_name() == "MaterialExpressionCustom",
            "Roughness is not connected to the ORM-G custom node")
    metallic = material_property_input(material, "MP_METALLIC")
    require(metallic is not None and metallic.get_class().get_name() == "MaterialExpressionConstant",
            "Metallic is not an explicit constant")
    require(abs(float(metallic.get_editor_property("r"))) < 1.0e-6,
            "Metallic constant is not zero")
    specular = material_property_input(material, "MP_SPECULAR")
    require(specular is not None and specular.get_class().get_name() == "MaterialExpressionConstant",
            "Specular is not an explicit constant")
    require(abs(float(specular.get_editor_property("r")) - 0.06) < 1.0e-4,
            "Specular constant is not 0.06")

    custom = [n for n in expressions if n.get_class().get_name() == "MaterialExpressionCustom"]
    require(any("needleDark" in str(n.get_editor_property("code")) for n in custom),
            "Needle recolor code is not persisted")
    require(any("ORM.G" in str(n.get_editor_property("code")) or "ROUGH" in str(n.get_editor_property("code"))
                for n in custom), "Roughness custom code is not persisted")
    return {
        "expression_count": len(expressions),
        "base_node": base.get_class().get_name(),
        "normal_node": normal.get_class().get_name(),
        "roughness_node": rough.get_class().get_name(),
        "metallic_node": metallic.get_class().get_name(),
        "metallic_value": float(metallic.get_editor_property("r")),
        "specular_value": float(specular.get_editor_property("r")),
    }


def main():
    mesh = load(MESH, ue.StaticMesh, "mesh")
    model = load(MODEL, ue.MaterialInstanceConstant, "material instance")
    mi = load(MI, ue.MaterialInstanceConstant, "intermediate material instance")
    base = load(BASE, ue.Material, "local master")

    require(model.get_editor_property("parent").get_path_name() == MI,
            "model.model no longer points to MI_StormFir_Default")
    require(mi.get_editor_property("parent").get_path_name() == BASE,
            "MI_StormFir_Default no longer points to the local master")
    require(mesh.get_editor_property("nanite_settings").enabled, "StormFir lost Nanite")

    base_texture = texture_for(model, "BaseColorTexture")
    normal_texture = texture_for(model, "NormalTexture")
    mr_texture = texture_for(model, "MetallicRoughnessTexture")
    require(base_texture.get_path_name() == TEX_BASE, "Unexpected BaseColor texture")
    require(normal_texture.get_path_name() == TEX_NORMAL, "Unexpected Normal texture")
    require(mr_texture.get_path_name() == TEX_MR, "Unexpected ORM texture")

    # This is a project-local master.  The generic Interchange material is
    # read only here so the report can prove that it was not repointed.
    shared = ASSET.load_asset(SHARED_BASE)
    require(isinstance(shared, ue.Material), "Shared Interchange base missing")
    shared_flags = {
        "used_with_instanced_static_meshes": bool(shared.get_editor_property("used_with_instanced_static_meshes")),
        "used_with_nanite": bool(shared.get_editor_property("used_with_nanite")),
    }

    base.modify()
    MEL.delete_all_material_expressions(base)
    base.set_editor_property("two_sided", True)
    base.set_editor_property("used_with_instanced_static_meshes", True)
    base.set_editor_property("used_with_nanite", True)
    base.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_DEFAULT_LIT)

    uv = expression(base, ue.MaterialExpressionTextureCoordinate, -1600, -300, coordinate_index=0)
    base_sample = texture_sample(
        base, "BaseColorTexture", base_texture,
        ue.MaterialSamplerType.SAMPLERTYPE_COLOR, -1230, -520,
    )
    normal_sample = texture_sample(
        base, "NormalTexture", normal_texture,
        ue.MaterialSamplerType.SAMPLERTYPE_NORMAL, -1230, 100,
    )
    mr_sample = texture_sample(
        base, "MetallicRoughnessTexture", mr_texture,
        ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, -1230, 620,
    )
    for sample in (base_sample, normal_sample, mr_sample):
        connect(uv, "", sample, "UVs", ("Coordinates",))

    recolor = make_custom(
        base,
        "StormFir wet conifer recolor: cyan atlas -> ink green needles, brown-grey bark",
        ("BASE",),
        BASE_HLSL,
        3,
        -600,
        -420,
    )
    connect(base_sample, "RGB", recolor, "BASE")
    connect_property(recolor, "", ue.MaterialProperty.MP_BASE_COLOR, "recolor")

    # Keep the authored tangent-space normal and the authored UVs.  The
    # normal map is not promoted to BaseColor anywhere in this graph.
    connect_property(normal_sample, "RGB", ue.MaterialProperty.MP_NORMAL, "normal")

    rough_mask = expression(
        base, ue.MaterialExpressionComponentMask, -850, 700,
        r=False, g=True, b=False, a=False,
    )
    connect(mr_sample, "RGB", rough_mask, "Input", ("",))
    roughness = make_custom(
        base,
        "StormFir canopy matte roughness from ORM.G (never ORM.R)",
        ("BASE", "ROUGH"),
        ROUGH_HLSL,
        1,
        -560,
        640,
    )
    connect(base_sample, "RGB", roughness, "BASE")
    connect(rough_mask, "", roughness, "ROUGH")
    connect_property(roughness, "", ue.MaterialProperty.MP_ROUGHNESS, "roughness")

    metallic = expression(base, ue.MaterialExpressionConstant, -560, 900, r=0.0)
    specular = expression(base, ue.MaterialExpressionConstant, -320, 900, r=0.06)
    connect_property(metallic, "", ue.MaterialProperty.MP_METALLIC, "metallic")
    connect_property(specular, "", ue.MaterialProperty.MP_SPECULAR, "specular")

    errors = MEL.recompile_material(base)
    require(not errors, "Material compile failed: " + "; ".join(str(e) for e in errors))
    require(ASSET.save_loaded_asset(base, False), "Cannot save local master")

    # Reapply the authored texture bindings on the draw-slot instance after the
    # parent graph reset.  This makes the binding independent of inherited
    # parameter display order and guarantees the same textures are used.
    for name, texture in (
        ("BaseColorTexture", base_texture),
        ("NormalTexture", normal_texture),
        ("MetallicRoughnessTexture", mr_texture),
    ):
        if hasattr(MEL, "set_material_instance_texture_parameter_value"):
            MEL.set_material_instance_texture_parameter_value(model, name, texture)
        MEL.set_material_instance_texture_parameter_value(mi, name, texture)
    for obj in (mi, model, mesh):
        require(ASSET.save_loaded_asset(obj, False), f"Cannot save {obj.get_path_name()}")

    base_after = ASSET.load_asset(BASE)
    model_after = ASSET.load_asset(MODEL)
    mi_after = ASSET.load_asset(MI)
    require(model_after.get_editor_property("parent").get_path_name() == MI,
            "model parent chain changed after save")
    require(mi_after.get_editor_property("parent").get_path_name() == BASE,
            "MI parent chain changed after save")
    graph = verify_graph(base_after)
    texture_readback = {
        name: MEL.get_material_instance_texture_parameter_value(model_after, name).get_path_name()
        for name in ("BaseColorTexture", "NormalTexture", "MetallicRoughnessTexture")
    }
    require(texture_readback["BaseColorTexture"] == TEX_BASE, "BaseColor binding changed after save")
    require(texture_readback["NormalTexture"] == TEX_NORMAL, "Normal binding changed after save")
    require(texture_readback["MetallicRoughnessTexture"] == TEX_MR, "ORM binding changed after save")

    report = {
        "schema": 1,
        "root_cause": {
            "normal_map_used_as_base": False,
            "base_color_image": TEX_BASE,
            "normal_image": TEX_NORMAL,
            "orm_image": TEX_MR,
            "orm_red_is_full_metallic": True,
            "orm_green_is_roughness": True,
        },
        "material": BASE,
        "mesh": MESH,
        "chain": [
            mesh.get_path_name(),
            model_after.get_path_name(),
            mi_after.get_path_name(),
            base_after.get_path_name(),
        ],
        "flags": {
            "two_sided": bool(base_after.get_editor_property("two_sided")),
            "used_with_instanced_static_meshes": bool(base_after.get_editor_property("used_with_instanced_static_meshes")),
            "used_with_nanite": bool(base_after.get_editor_property("used_with_nanite")),
            "nanite_mesh": bool(mesh.get_editor_property("nanite_settings").enabled),
        },
        "textures": texture_readback,
        "graph": graph,
        "shared_interchange_flags_read_only": shared_flags,
        "saved_assets": [BASE, MI, MODEL, MESH],
    }
    REPORT.parent.mkdir(parents=True, exist_ok=True)
    REPORT.write_text(json.dumps(report, indent=2) + "\n")
    ue.log("ASH_STORM_FIR_MATERIAL_FIX_OK " + json.dumps(report, sort_keys=True))
    print("ASH_STORM_FIR_MATERIAL_FIX_OK " + json.dumps(report, sort_keys=True), flush=True)


if __name__ == "__main__":
    main()
