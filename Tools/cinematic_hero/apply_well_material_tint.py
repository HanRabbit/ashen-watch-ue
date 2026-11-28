"""Insert one reversible local tint multiply after the well BaseColor sample.

Run only in a dedicated UnrealEditor-Cmd process:
  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript \
    -script=Tools/cinematic_hero/apply_well_material_tint.py \
    -unattended -NullRHI -NoSound -NoSourceControl -NoLiveCoding

This is material-only and incremental:
  * no GLB import/reimport and no mesh edit;
  * no asset deletion or duplicate material;
  * the existing BaseColor/Normal/MetallicRoughness samples and material slot stay intact;
  * only M_AW_CinematicHero_Well gains `AW_WellLocalTint` and one Multiply node.

Environment:
  AW_WELL_TINT="R,G,B"       Linear multiplier, default "0.90,0.76,0.62"
  AW_WELL_TINT_REVERT=1      Reconnect BaseColor directly; keep all nodes for rollback

Expected log markers:
  ASH_WELL_LOCAL_TINT_OK
  ASH_WELL_LOCAL_TINT_REVERTED
"""
from __future__ import annotations

import os

import unreal as ue

MATERIAL_PATH = "/Game/ThreePlayable/CinematicHero/Materials/M_AW_CinematicHero_Well"
BASE_PARAMETER = "BaseColor"
NORMAL_PARAMETER = "Normal"
TINT_PARAMETER = "AW_WellLocalTint"
DEFAULT_TINT = (0.90, 0.76, 0.62)
METADATA_KEY = "AshWellLocalTintVersion"
METADATA_VERSION = "1"

ASSET = ue.EditorAssetLibrary
MEL = ue.MaterialEditingLibrary


def require(condition: bool, message: str) -> None:
    if not condition:
        raise RuntimeError(message)


def parse_tint() -> tuple[float, float, float]:
    raw = os.environ.get("AW_WELL_TINT", "").strip()
    if not raw:
        return DEFAULT_TINT
    parts = [part.strip() for part in raw.split(",")]
    require(len(parts) == 3, 'AW_WELL_TINT must be "R,G,B"')
    values = tuple(float(part) for part in parts)
    require(all(0.0 <= value <= 2.0 for value in values),
            "AW_WELL_TINT channels must be in [0, 2]")
    return values


def expressions(material) -> list:
    return list(MEL.get_material_expressions(material))


def parameter_name(node) -> str:
    try:
        return str(node.get_editor_property("parameter_name"))
    except Exception:
        return ""


def find_parameter(material, parameter_type, name: str):
    matches = [
        node for node in expressions(material)
        if isinstance(node, parameter_type) and parameter_name(node) == name
    ]
    require(len(matches) <= 1, f"Duplicate material parameter {name}: {len(matches)}")
    return matches[0] if matches else None


def input_node(node, input_name: str):
    try:
        value = node.get_editor_property(input_name)
        return value.expression
    except Exception:
        return None


def connect_candidates(source, output: str, target, input_name: str) -> bool:
    for source_output in (output, "RGB", "RGBA", ""):
        for target_input in (input_name, ""):
            try:
                if MEL.connect_material_expressions(source, source_output, target, target_input):
                    return True
            except Exception:
                continue
    return False


def connect_input(source, output: str, target, input_name: str) -> None:
    if input_node(target, input_name) == source:
        return
    require(connect_candidates(source, output, target, input_name),
            f"Cannot connect {source.get_name()} -> {target.get_name()}.{input_name}")


def connect_property(material, source, output: str, prop) -> None:
    if MEL.get_material_property_input_node(material, prop) == source:
        return
    for candidate in (output, "RGB", "RGBA", ""):
        try:
            if MEL.connect_material_property(source, candidate, prop):
                return
        except Exception:
            continue
    raise RuntimeError(f"Cannot connect {source.get_name()} to material property {prop}")


def read_normal_green_flip(texture) -> bool | None:
    for property_name in ("flip_green_channel", "b_flip_green_channel", "bFlipGreenChannel"):
        try:
            return bool(texture.get_editor_property(property_name))
        except Exception:
            continue
    return None


def create_vector_parameter(material, value: tuple[float, float, float]):
    node = MEL.create_material_expression(material, ue.MaterialExpressionVectorParameter, -820, -430)
    require(node is not None, "Cannot create AW_WellLocalTint")
    node.set_editor_property("parameter_name", TINT_PARAMETER)
    node.set_editor_property("default_value", ue.LinearColor(value[0], value[1], value[2], 1.0))
    for property_name, property_value in (
        ("group", "AW Well Material A/B"),
        ("sort_priority", 10),
    ):
        try:
            node.set_editor_property(property_name, property_value)
        except Exception:
            pass
    return node


def find_local_multiply(material, base_sample, tint):
    for node in expressions(material):
        if not isinstance(node, ue.MaterialExpressionMultiply):
            continue
        a = input_node(node, "A")
        b = input_node(node, "B")
        if (a == base_sample and b == tint) or (a == tint and b == base_sample):
            return node
    return None


def main() -> None:
    require(ASSET.does_asset_exist(MATERIAL_PATH), f"Missing material: {MATERIAL_PATH}")
    material = ue.load_asset(MATERIAL_PATH)
    require(isinstance(material, ue.Material), f"Not a Material: {MATERIAL_PATH}")

    base_sample = find_parameter(material, ue.MaterialExpressionTextureSampleParameter2D, BASE_PARAMETER)
    normal_sample = find_parameter(material, ue.MaterialExpressionTextureSampleParameter2D, NORMAL_PARAMETER)
    require(base_sample is not None, f"Missing texture parameter {BASE_PARAMETER}")
    require(normal_sample is not None, f"Missing texture parameter {NORMAL_PARAMETER}")

    normal_input = MEL.get_material_property_input_node(material, ue.MaterialProperty.MP_NORMAL)
    require(normal_input == normal_sample,
            "Normal must remain a direct Normal texture sample -> MP_NORMAL; no second flip/remap")
    normal_texture = normal_sample.get_editor_property("texture")
    green_flip = read_normal_green_flip(normal_texture)
    require(green_flip is not False,
            "Source normal texture has bFlipGreenChannel=false; expected the glTF import's single green flip")

    if os.environ.get("AW_WELL_TINT_REVERT") == "1":
        connect_property(material, base_sample, "RGB", ue.MaterialProperty.MP_BASE_COLOR)
        ASSET.set_metadata_tag(material, METADATA_KEY, "reverted")
        errors = MEL.recompile_material(material)
        require(not errors, f"Material compile errors: {errors}")
        require(ASSET.save_loaded_asset(material, False), f"Cannot save {MATERIAL_PATH}")
        print("ASH_WELL_LOCAL_TINT_REVERTED " + MATERIAL_PATH, flush=True)
        return

    tint_value = parse_tint()
    tint = find_parameter(material, ue.MaterialExpressionVectorParameter, TINT_PARAMETER)
    if tint is None:
        tint = create_vector_parameter(material, tint_value)
    else:
        tint.set_editor_property("default_value", ue.LinearColor(tint_value[0], tint_value[1], tint_value[2], 1.0))

    current_input = MEL.get_material_property_input_node(material, ue.MaterialProperty.MP_BASE_COLOR)
    multiply = find_local_multiply(material, base_sample, tint)
    if multiply is None:
        require(current_input == base_sample,
                "BaseColor is not directly sampled or using the known local-tint multiply; refusing to override it")
        multiply = MEL.create_material_expression(material, ue.MaterialExpressionMultiply, -540, -430)
        require(multiply is not None, "Cannot create BaseColor local-tint Multiply")
        connect_input(base_sample, "RGB", multiply, "A")
        connect_input(tint, "", multiply, "B")
        connect_property(material, multiply, "", ue.MaterialProperty.MP_BASE_COLOR)
    elif current_input != multiply:
        require(current_input == base_sample,
                "An untagged BaseColor node is already connected; refusing to override it")
        connect_input(base_sample, "RGB", multiply, "A")
        connect_input(tint, "", multiply, "B")
        connect_property(material, multiply, "", ue.MaterialProperty.MP_BASE_COLOR)

    ASSET.set_metadata_tag(material, METADATA_KEY, METADATA_VERSION)
    errors = MEL.recompile_material(material)
    require(not errors, f"Material compile errors: {errors}")
    require(ASSET.save_loaded_asset(material, False), f"Cannot save {MATERIAL_PATH}")

    print(
        "ASH_WELL_LOCAL_TINT_OK "
        f"material={MATERIAL_PATH} tint=({tint_value[0]:.3f},{tint_value[1]:.3f},{tint_value[2]:.3f}) "
        f"normal_green_flip={green_flip} normal_binding=direct",
        flush=True,
    )


main()
