"""Read-only restart verification for the StormFir project-local material fix.

Run in a fresh NullRHI commandlet:
  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript \
    -script=Tools/cinematic_forest/verify_storm_fir_material.py \
    -unattended -NullRHI -NoSourceControl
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
TEX = {
    "BaseColorTexture": "/Game/ThreePlayable/CinematicDressing/Source/StormFir/StormFir/Textures/texture_diffuse.texture_diffuse",
    "NormalTexture": "/Game/ThreePlayable/CinematicDressing/Source/StormFir/StormFir/Textures/texture_normal.texture_normal",
    "MetallicRoughnessTexture": "/Game/ThreePlayable/CinematicDressing/Source/StormFir/StormFir/Textures/texture_metallic-texture_roughness.texture_metallic-texture_roughness",
}
SHARED = "/InterchangeAssets/gltf/M_Default.M_Default"
OUT = ROOT / "Tools/cinematic_forest/material-verify-after-restart.json"
A = ue.EditorAssetLibrary
M = ue.MaterialEditingLibrary


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def load(path, typ):
    obj = A.load_asset(path)
    require(isinstance(obj, typ), f"missing {typ.__name__}: {path}")
    return obj


mesh = load(MESH, ue.StaticMesh)
model = load(MODEL, ue.MaterialInstanceConstant)
mi = load(MI, ue.MaterialInstanceConstant)
base = load(BASE, ue.Material)
shared = load(SHARED, ue.Material)

require(mesh.get_editor_property("nanite_settings").enabled, "mesh Nanite is off")
require(mesh.get_num_triangles(0) >= 179000, "StormFir triangle count regressed")
require(len(mesh.static_materials) == 1, "unexpected StormFir slots")
require(mesh.static_materials[0].material_interface.get_path_name() == MODEL, "draw slot is not model.model")
require(model.get_editor_property("parent").get_path_name() == MI, "model parent chain is broken")
require(mi.get_editor_property("parent").get_path_name() == BASE, "MI parent chain is broken")
require(bool(base.get_editor_property("two_sided")), "master is not two-sided")
require(bool(base.get_editor_property("used_with_instanced_static_meshes")), "master lost ISM usage")
require(bool(base.get_editor_property("used_with_nanite")), "master lost Nanite usage")

textures = {}
for name, expected in TEX.items():
    tex = M.get_material_instance_texture_parameter_value(model, name)
    require(isinstance(tex, ue.Texture2D), f"missing {name}")
    require(tex.get_path_name() == expected, f"{name} is {tex.get_path_name()}, expected {expected}")
    textures[name] = tex.get_path_name()

expressions = list(M.get_material_expressions(base))
classes = [n.get_class().get_name() for n in expressions]
custom = [n for n in expressions if n.get_class().get_name() == "MaterialExpressionCustom"]
base_out = M.get_material_property_input_node(base, ue.MaterialProperty.MP_BASE_COLOR)
normal_out = M.get_material_property_input_node(base, ue.MaterialProperty.MP_NORMAL)
rough_out = M.get_material_property_input_node(base, ue.MaterialProperty.MP_ROUGHNESS)
metal_out = M.get_material_property_input_node(base, ue.MaterialProperty.MP_METALLIC)
spec_out = M.get_material_property_input_node(base, ue.MaterialProperty.MP_SPECULAR)
require(base_out is not None and base_out.get_class().get_name() == "MaterialExpressionCustom", "base output not custom")
require(normal_out is not None and normal_out.get_class().get_name() == "MaterialExpressionTextureSampleParameter2D", "normal output not texture")
require(rough_out is not None and rough_out.get_class().get_name() == "MaterialExpressionCustom", "roughness output not custom")
require(metal_out is not None and metal_out.get_class().get_name() == "MaterialExpressionConstant", "metallic output not constant")
require(spec_out is not None and spec_out.get_class().get_name() == "MaterialExpressionConstant", "specular output not constant")
require(abs(float(metal_out.get_editor_property("r"))) < 1e-6, "metallic is not zero")
require(abs(float(spec_out.get_editor_property("r")) - 0.06) < 1e-4, "specular is not 0.06")
require(any("needleDark" in str(n.get_editor_property("code")) for n in custom), "recolor code missing")
require(any("ROUGH" in str(n.get_editor_property("code")) for n in custom), "roughness custom code missing")

report = {
    "mesh": MESH,
    "triangles": int(mesh.get_num_triangles(0)),
    "nanite": bool(mesh.get_editor_property("nanite_settings").enabled),
    "material": BASE,
    "parent_chain": [MODEL, MI, BASE],
    "flags": {
        "two_sided": bool(base.get_editor_property("two_sided")),
        "used_with_instanced_static_meshes": bool(base.get_editor_property("used_with_instanced_static_meshes")),
        "used_with_nanite": bool(base.get_editor_property("used_with_nanite")),
    },
    "textures": textures,
    "outputs": {
        "base": base_out.get_class().get_name(),
        "normal": normal_out.get_class().get_name(),
        "roughness": rough_out.get_class().get_name(),
        "metallic": float(metal_out.get_editor_property("r")),
        "specular": float(spec_out.get_editor_property("r")),
    },
    "expression_classes": classes,
    "shared_interchange_flags": {
        "used_with_instanced_static_meshes": bool(shared.get_editor_property("used_with_instanced_static_meshes")),
        "used_with_nanite": bool(shared.get_editor_property("used_with_nanite")),
    },
    "post_restart": True,
}
OUT.parent.mkdir(parents=True, exist_ok=True)
OUT.write_text(json.dumps(report, indent=2) + "\n")
print("ASH_STORM_FIR_MATERIAL_VERIFY_OK " + json.dumps(report, sort_keys=True), flush=True)
