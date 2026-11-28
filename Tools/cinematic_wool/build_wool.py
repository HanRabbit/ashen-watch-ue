"""Build an independent, non-bound wool material candidate.

The only graph operation missing from Unreal Python is the hidden
``MP_CustomData0`` material property. ``AshWoolMaterialBridge`` is an
editor-only AshenWatchTests helper that performs that connection in C++.

This script intentionally does not assign the candidate to the runtime
WatchmanOutfit meshes and does not load/save a map. It duplicates the authored
cloth material, preserves its WPO/normal/texture graph, adds the wool fibre
parameters, saves the candidate, and writes a readback report.

Run in a dedicated editor commandlet:
  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript \
    -script=Tools/cinematic_wool/build_wool.py -unattended -NullRHI
"""
from __future__ import annotations

import json
from pathlib import Path

import unreal as u

ASSET = u.EditorAssetLibrary
EDIT = u.MaterialEditingLibrary
PROJECT = Path(u.Paths.project_dir()).resolve()

OUTFIT = "/Game/ThreePlayable/Characters/WatchmanOutfit"
SOURCE_PATH = f"{OUTFIT}/Materials/M_AW_WatchmanClothRuntime"
CANDIDATE_DIR = f"{OUTFIT}/Candidates"
CANDIDATE_PATH = f"{CANDIDATE_DIR}/M_AW_WatchmanWoolCandidate"
MESH_ROOT = f"{OUTFIT}/StaticMeshes"

WOOL_TINT = u.LinearColor(0.14, 0.121, 0.097, 1.0)
WOOL_AMOUNT = 0.34


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def property_node(material, property_name):
    return EDIT.get_material_property_input_node(material, getattr(u.MaterialProperty, property_name))


def custom_expression_signature(node):
    if node is None:
        return None
    result = {"class": node.get_class().get_name()}
    for property_name in ("code", "description", "output_type"):
        try:
            result[property_name] = str(node.get_editor_property(property_name))
        except Exception:
            result[property_name] = None
    return result


def texture_parameters(material):
    parameters = {}
    for parameter_name in sorted(EDIT.get_texture_parameter_names(material), key=str):
        texture = EDIT.get_material_default_texture_parameter_value(material, parameter_name)
        parameters[str(parameter_name)] = str(texture.get_path_name()) if texture else None
    return parameters


def vector_parameter(material, name, value, x, y):
    node = EDIT.create_material_expression(material, u.MaterialExpressionVectorParameter, x, y)
    require(node is not None, f"Could not create {name}")
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    return node


def connect_property(node, output_name, material, property_name):
    require(
        EDIT.connect_material_property(node, output_name, getattr(u.MaterialProperty, property_name)),
        f"Could not connect {node.get_name()} to {property_name}",
    )


def main():
    require(ASSET.does_asset_exist(SOURCE_PATH), f"Missing source material: {SOURCE_PATH}")
    require(hasattr(u, "AshWoolMaterialBridge"), "Editor helper AshWoolMaterialBridge is not loaded")
    bridge = getattr(u, "AshWoolMaterialBridge")

    source = ASSET.load_asset(SOURCE_PATH)
    require(isinstance(source, u.Material), f"Source is not a Material: {SOURCE_PATH}")
    source_textures = texture_parameters(source)
    source_wpo = property_node(source, "MP_WORLD_POSITION_OFFSET")
    source_normal = property_node(source, "MP_NORMAL")
    source_wpo_signature = custom_expression_signature(source_wpo)
    source_normal_signature = custom_expression_signature(source_normal)
    require(source_wpo is not None, "Source material has no WPO graph")
    require(source_normal is not None, "Source material has no normal graph")

    if not ASSET.does_directory_exist(CANDIDATE_DIR):
        require(ASSET.make_directory(CANDIDATE_DIR), f"Cannot create {CANDIDATE_DIR}")
    if ASSET.does_asset_exist(CANDIDATE_PATH):
        candidate = ASSET.load_asset(CANDIDATE_PATH)
    else:
        candidate = ASSET.duplicate_asset(SOURCE_PATH, CANDIDATE_PATH)
    require(isinstance(candidate, u.Material), f"Could not create candidate Material: {CANDIDATE_PATH}")

    # Duplicate in place is intentional: preserve the authored WPO, normal,
    # weathering and texture parameter graph, then add only the fibre lobe.
    candidate.set_editor_property("shading_model", u.MaterialShadingModel.MSM_CLOTH)

    tint = property_node(candidate, "MP_SUBSURFACE_COLOR")
    if tint is None:
        tint = vector_parameter(candidate, "WoolFibreTint", WOOL_TINT, -500, 1610)
        connect_property(tint, "", candidate, "MP_SUBSURFACE_COLOR")
    else:
        require(isinstance(tint, u.MaterialExpressionVectorParameter),
                "Existing MP_SUBSURFACE_COLOR is not the expected vector parameter")
        tint.set_editor_property("parameter_name", "WoolFibreTint")
        tint.set_editor_property("default_value", WOOL_TINT)

    fibre = bridge.ensure_custom_data0_scalar(
        candidate, "WoolFibreAmount", WOOL_AMOUNT, -500, 1790
    )
    require(isinstance(fibre, u.MaterialExpressionScalarParameter),
            "Bridge did not return a scalar parameter for MP_CustomData0")
    require(bridge.has_custom_data0_input(candidate), "MP_CustomData0 connection was not created")
    require(bridge.get_custom_data0_input_node(candidate) is not None,
            "MP_CustomData0 input node readback is empty")

    candidate_wpo = property_node(candidate, "MP_WORLD_POSITION_OFFSET")
    candidate_normal = property_node(candidate, "MP_NORMAL")
    require(candidate_wpo is not None, "Candidate lost WPO")
    require(candidate_normal is not None, "Candidate lost normal")
    require(candidate_wpo.get_class() == source_wpo.get_class(),
            "Candidate WPO node class changed")
    require(candidate_normal.get_class() == source_normal.get_class(),
            "Candidate normal node class changed")
    candidate_wpo_signature = custom_expression_signature(candidate_wpo)
    candidate_normal_signature = custom_expression_signature(candidate_normal)
    require(candidate_wpo_signature == source_wpo_signature,
            "Candidate WPO custom expression changed")
    require(candidate_normal_signature == source_normal_signature,
            "Candidate normal custom expression changed")

    candidate_textures = texture_parameters(candidate)
    require(candidate_textures == source_textures,
            f"Candidate texture set changed: source={source_textures} candidate={candidate_textures}")

    require(not EDIT.recompile_material(candidate), "Wool candidate material failed to compile")
    require(ASSET.save_loaded_asset(candidate, False), f"Cannot save {CANDIDATE_PATH}")

    # Read-only equipment audit: prove this script did not rebind runtime meshes.
    slot_report = {}
    for part in ("Cloak", "Mantle", "Hood"):
        mesh_path = f"{MESH_ROOT}/SM_AW_Watchman{part}Runtime"
        mesh = ASSET.load_asset(mesh_path)
        require(isinstance(mesh, u.StaticMesh), f"Missing runtime mesh: {mesh_path}")
        slot_report[part] = [
            str(slot.material_interface.get_path_name()) if slot.material_interface else None
            for slot in mesh.static_materials
        ]

    report = {
        "schema": 1,
        "source": SOURCE_PATH,
        "candidate": CANDIDATE_PATH,
        "bound_to_runtime_meshes": False,
        "shading_model": str(candidate.get_editor_property("shading_model")),
        "wool_fibre_tint": [WOOL_TINT.r, WOOL_TINT.g, WOOL_TINT.b, WOOL_TINT.a],
        "wool_fibre_amount": WOOL_AMOUNT,
        "custom_data0_node": fibre.get_name(),
        "custom_data0_readback": bridge.get_custom_data0_input_node(candidate).get_name(),
        "wpo_node_class": candidate_wpo.get_class().get_name(),
        "normal_node_class": candidate_normal.get_class().get_name(),
        "wpo_signature_match": candidate_wpo_signature == source_wpo_signature,
        "normal_signature_match": candidate_normal_signature == source_normal_signature,
        "subsurface_node_class": tint.get_class().get_name(),
        "subsurface_parameter": str(tint.get_editor_property("parameter_name")),
        "textures": candidate_textures,
        "runtime_material_slots": slot_report,
    }
    saved = PROJECT / "Saved/CinematicWool"
    saved.mkdir(parents=True, exist_ok=True)
    report_path = saved / "candidate-report.json"
    report_path.write_text(json.dumps(report, indent=2, default=str) + "\n")

    print("ASH_WOOL_SOURCE " + SOURCE_PATH, flush=True)
    print("ASH_WOOL_CANDIDATE " + CANDIDATE_PATH, flush=True)
    print("ASH_WOOL_CUSTOM_DATA0 " + fibre.get_name(), flush=True)
    print("ASH_WOOL_WPO_PRESERVED " + candidate_wpo.get_class().get_name(), flush=True)
    print("ASH_WOOL_NORMAL_PRESERVED " + candidate_normal.get_class().get_name(), flush=True)
    print("ASH_WOOL_TEXTURES_PRESERVED " + json.dumps(candidate_textures, sort_keys=True), flush=True)
    print("ASH_WOOL_RUNTIME_BINDING_NONE " + json.dumps(slot_report, sort_keys=True), flush=True)
    print("ASH_WOOL_REPORT " + str(report_path), flush=True)
    print("ASH_WOOL_OK", flush=True)


if __name__ == "__main__":
    main()
