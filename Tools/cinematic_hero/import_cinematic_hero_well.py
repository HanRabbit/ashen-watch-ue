"""Import the authored Hyper3D well into /Game/ThreePlayable/CinematicHero.

Run in a dedicated UnrealEditor-Cmd Python process:
  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript \
    -script=Tools/cinematic_hero/import_cinematic_hero_well.py \
    -unattended -NullRHI -NoSound -NoSourceControl -NoLiveCoding

Safety rules:
  * Missing SourceArt/cinematic_hero/Well.glb => exit 0 without touching assets.
  * Import is staged; only one StaticMesh and the three expected PBR roles pass.
  * Final assets live under /Game/ThreePlayable (already DirectoriesToAlwaysCook).
  * This script never loads, saves, or edits a map.
  * The runtime C++ subsystem remains the only mount point.

Environment:
  AW_CINEMATIC_HERO_VERIFY=1   Validate the existing final assets only.
"""
from __future__ import annotations

import hashlib
import json
import os
import sys
from pathlib import Path

import unreal as ue

HERE = Path(__file__).resolve().parent
PROJECT = Path(ue.Paths.project_dir()).resolve()
SOURCE = PROJECT / "SourceArt/cinematic_hero/Well.glb"
REPORT = HERE / "well_import_report.json"

ROOT = "/Game/ThreePlayable/CinematicHero"
STAGING = f"{ROOT}/Staging"
STATIC_DEST = f"{ROOT}/StaticMeshes"
MATERIAL_DEST = f"{ROOT}/Materials"
TEXTURE_DEST = f"{ROOT}/Textures"

MESH_NAME = "SM_AW_CinematicHero_Well"
MESH_PATH = f"{STATIC_DEST}/{MESH_NAME}"
MATERIAL_NAME = "M_AW_CinematicHero_Well"
MATERIAL_PATH = f"{MATERIAL_DEST}/{MATERIAL_NAME}"
TEXTURE_PATHS = {
    "base_color": f"{TEXTURE_DEST}/T_AW_CinematicHero_Well_BaseColor",
    "normal": f"{TEXTURE_DEST}/T_AW_CinematicHero_Well_Normal",
    "metallic_roughness": f"{TEXTURE_DEST}/T_AW_CinematicHero_Well_MetallicRoughness",
}

VERIFY_ONLY = os.environ.get("AW_CINEMATIC_HERO_VERIFY") == "1"

ASSET = ue.EditorAssetLibrary
ASSET_TOOLS = ue.AssetToolsHelpers.get_asset_tools()
MEL = ue.MaterialEditingLibrary


def require(condition: bool, message: str) -> None:
    if not condition:
        raise RuntimeError(message)


def digest(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def object_path(package: str) -> str:
    return f"{package}.{package.rsplit('/', 1)[-1]}"


def require_dir(path: str) -> None:
    if not ASSET.does_directory_exist(path):
        require(ASSET.make_directory(path), f"Cannot create {path}")


def delete_asset(path: str) -> None:
    if ASSET.does_asset_exist(path):
        require(ASSET.delete_asset(path), f"Cannot delete {path}")


def asset_name(path: str) -> str:
    return path.rsplit("/", 1)[-1].lower()


def all_assets_under(path: str) -> list:
    if not ASSET.does_directory_exist(path):
        return []
    result = []
    for item in ASSET.list_assets(path, recursive=True, include_folder=False):
        asset = ue.load_asset(str(item))
        if asset is not None:
            result.append(asset)
    return result


def import_glb() -> list:
    if ASSET.does_directory_exist(STAGING):
        require(ASSET.delete_directory(STAGING), f"Cannot clear previous staging directory {STAGING}")
    task = ue.AssetImportTask()
    task.filename = str(SOURCE)
    task.destination_path = STAGING
    task.automated = True
    task.replace_existing = True
    task.save = True
    ASSET_TOOLS.import_asset_tasks([task])
    imported = [str(path) for path in task.imported_object_paths]
    require(imported, "Interchange imported no objects from Well.glb")
    ue.log("ASH_CINEMATIC_HERO_IMPORTED " + ", ".join(imported))
    return all_assets_under(STAGING)


def texture_role(asset) -> str | None:
    name = asset.get_name().lower()
    if "normal" in name:
        return "normal"
    if "metallic" in name and "rough" in name:
        return "metallic_roughness"
    if "orm" in name or "metallicroughness" in name:
        return "metallic_roughness"
    if "diffuse" in name or "basecolor" in name or "albedo" in name:
        return "base_color"
    return None


def texture_size(texture) -> tuple[int, int]:
    for method in ("blueprint_get_size_x", "get_size_x"):
        try:
            x = int(getattr(texture, method)())
            y_method = "blueprint_get_size_y" if method == "blueprint_get_size_x" else "get_size_y"
            return x, int(getattr(texture, y_method)())
        except Exception:
            continue
    try:
        size = texture.get_editor_property("imported_size")
        return int(size.x), int(size.y)
    except Exception:
        return 0, 0


def configure_textures(textures: dict[str, object]) -> None:
    settings = {
        "base_color": (True, "TC_DEFAULT"),
        "normal": (False, "TC_NORMALMAP"),
        "metallic_roughness": (False, "TC_MASKS"),
    }
    for role, texture in textures.items():
        srgb, compression_name = settings[role]
        texture.set_editor_property("srgb", srgb)
        compression = getattr(ue.TextureCompressionSettings, compression_name, None)
        require(compression is not None, f"Missing texture compression enum {compression_name}")
        texture.set_editor_property("compression_settings", compression)
        lod_group = getattr(ue.TextureGroup, "TEXTUREGROUP_WORLD", None)
        if lod_group is not None:
            texture.set_editor_property("lod_group", lod_group)
        require(ASSET.save_loaded_asset(texture, False), f"Cannot save texture {texture.get_path_name()}")


def expression(material, cls, x: int, y: int, **properties):
    node = MEL.create_material_expression(material, cls, x, y)
    require(node is not None, f"Cannot create {cls.__name__}")
    for name, value in properties.items():
        node.set_editor_property(name, value)
    return node


def input_names(node) -> list[str]:
    try:
        return [str(name) for name in MEL.get_material_expression_input_names(node)]
    except Exception:
        return []


def output_names(node) -> list[str]:
    try:
        return [str(name) for name in MEL.get_material_expression_output_names(node)]
    except Exception:
        return []


def connect(source, output: str, target, input_name: str) -> None:
    source_candidates = [output]
    for candidate in ("", "RGB", "RGBA", "XYZ", "R", "G", "B", "A", "None"):
        if candidate not in source_candidates:
            source_candidates.append(candidate)
    source_candidates += [name for name in output_names(source) if name not in source_candidates]
    target_candidates = [input_name]
    for candidate in ("", "None", "Input", "UVs", "Coordinates", "A", "B", "Alpha"):
        if candidate not in target_candidates:
            target_candidates.append(candidate)
    target_candidates += [name for name in input_names(target) if name not in target_candidates]
    for src in source_candidates:
        for dst in target_candidates:
            try:
                if MEL.connect_material_expressions(source, src, target, dst):
                    return
            except Exception:
                continue
    raise RuntimeError(
        f"Cannot connect {source.get_class().get_name()}:{output_names(source)} -> "
        f"{target.get_class().get_name()}:{input_names(target)}"
    )


def connect_property(source, output: str, prop) -> None:
    candidates = [output, "", "RGB", "RGBA", "R", "G", "B", "A"]
    seen = set()
    for candidate in candidates:
        if candidate in seen:
            continue
        seen.add(candidate)
        try:
            if MEL.connect_material_property(source, candidate, prop):
                return
        except Exception:
            continue
    raise RuntimeError(f"Cannot connect {source.get_class().get_name()} to {prop}")


def create_material(textures: dict[str, object]):
    require_dir(MATERIAL_DEST)
    delete_asset(MATERIAL_PATH)
    material = ASSET_TOOLS.create_asset(MATERIAL_NAME, MATERIAL_DEST, ue.Material, ue.MaterialFactoryNew())
    require(isinstance(material, ue.Material), f"Cannot create {MATERIAL_PATH}")
    material.set_editor_property("two_sided", True)
    material.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
    material.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_DEFAULT_LIT)

    uv = expression(material, ue.MaterialExpressionTextureCoordinate, -1450, -100, coordinate_index=0)
    base = expression(
        material, ue.MaterialExpressionTextureSampleParameter2D, -1100, -450,
        parameter_name="BaseColor", texture=textures["base_color"],
        sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_COLOR,
    )
    normal = expression(
        material, ue.MaterialExpressionTextureSampleParameter2D, -1100, -120,
        parameter_name="Normal", texture=textures["normal"],
        sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_NORMAL,
    )
    mr = expression(
        material, ue.MaterialExpressionTextureSampleParameter2D, -1100, 220,
        parameter_name="MetallicRoughness", texture=textures["metallic_roughness"],
        sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_MASKS,
    )
    for sample in (base, normal, mr):
        connect(uv, "", sample, "UVs")
    connect_property(base, "RGB", ue.MaterialProperty.MP_BASE_COLOR)
    connect_property(normal, "RGB", ue.MaterialProperty.MP_NORMAL)

    rough = expression(
        material, ue.MaterialExpressionComponentMask, -700, 220,
        r=False, g=True, b=False, a=False,
    )
    connect(mr, "RGB", rough, "")
    connect_property(rough, "G", ue.MaterialProperty.MP_ROUGHNESS)

    metallic = expression(
        material, ue.MaterialExpressionComponentMask, -700, 420,
        r=False, g=False, b=True, a=False,
    )
    connect(mr, "RGB", metallic, "")
    connect_property(metallic, "B", ue.MaterialProperty.MP_METALLIC)

    errors = MEL.recompile_material(material)
    require(not errors, f"{MATERIAL_PATH}: material compile errors: {errors}")
    require(ASSET.save_loaded_asset(material, False), f"Cannot save {MATERIAL_PATH}")
    return material


def enable_nanite(mesh) -> None:
    settings = mesh.get_editor_property("nanite_settings").copy()
    settings.enabled = True
    # Keep the authored topology on platforms that need conventional rendering.
    # get_num_triangles(0) reads this fallback, not Nanite input triangles.
    settings.keep_percent_triangles = 1.0
    settings.fallback_target = ue.NaniteFallbackTarget.PERCENT_TRIANGLES
    settings.fallback_percent_triangles = 1.0
    settings.fallback_relative_error = 0.0
    settings.explicit_tangents = True
    subsystem = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    if subsystem:
        subsystem.set_nanite_settings(mesh, settings, True)
    else:
        mesh.set_editor_property("nanite_settings", settings)
    require(ASSET.save_loaded_asset(mesh, False), f"Cannot save Nanite settings for {mesh.get_name()}")
    require(mesh.get_editor_property("nanite_settings").enabled, f"Nanite did not enable on {mesh.get_name()}")


def mesh_bounds(mesh) -> tuple[list[float], list[float]]:
    bounds = mesh.get_bounding_box()
    return (
        [float(bounds.min.x), float(bounds.min.y), float(bounds.min.z)],
        [float(bounds.max.x), float(bounds.max.y), float(bounds.max.z)],
    )


def verify_assets(source_report: dict | None = None) -> dict:
    for path in (MESH_PATH, MATERIAL_PATH, *TEXTURE_PATHS.values()):
        require(ASSET.does_asset_exist(path), f"Missing final asset {path}")

    mesh = ue.load_asset(MESH_PATH)
    require(isinstance(mesh, ue.StaticMesh), f"{MESH_PATH} is not a StaticMesh")
    material = ue.load_asset(MATERIAL_PATH)
    require(isinstance(material, ue.Material), f"{MATERIAL_PATH} is not a Material")
    textures = {}
    for role, path in TEXTURE_PATHS.items():
        texture = ue.load_asset(path)
        require(isinstance(texture, ue.Texture2D), f"{path} is not a Texture2D")
        textures[role] = texture

    slots = list(mesh.static_materials)
    require(len(slots) == 1, f"{MESH_PATH}: expected one material slot, got {len(slots)}")
    require(slots[0].material_interface == material, f"{MESH_PATH}: wrong material slot")
    require(mesh.get_editor_property("nanite_settings").enabled, f"{MESH_PATH}: Nanite disabled")
    triangle_count = int(mesh.get_num_triangles(0))
    require(triangle_count >= 250_000, f"{MESH_PATH}: not high-poly ({triangle_count} triangles)")

    lower, upper = mesh_bounds(mesh)
    require(upper[2] - lower[2] > 150.0, f"{MESH_PATH}: implausible height")
    require(all(upper[i] >= lower[i] for i in range(3)), f"{MESH_PATH}: invalid bounds")

    if source_report is not None:
        expected_lower = source_report["bounds_ue_cm"]["min"]
        expected_upper = source_report["bounds_ue_cm"]["max"]
        source_triangles = int(source_report["counts"]["triangles"])
        require(source_triangles == 300_000, f"Unexpected source triangle count {source_triangles}")
        require(int(0.99 * source_triangles) <= triangle_count <= source_triangles,
                f"{MESH_PATH}: UE LOD0 {triangle_count} differs from source {source_triangles}")
        drift = max(abs(value - expected) for value, expected in zip(lower + upper, expected_lower + expected_upper))
        require(drift <= 1.0, f"{MESH_PATH}: bounds drift {drift:.3f} cm")

    for role, texture in textures.items():
        width, height = texture_size(texture)
        require(width >= 1024 and height >= 1024, f"{texture.get_name()}: too small ({width}x{height})")

    lower, upper = mesh_bounds(mesh)
    result = {
        "mesh": MESH_PATH,
        "material": MATERIAL_PATH,
        "textures": TEXTURE_PATHS,
        "triangle_count": triangle_count,
        "bounds_ue_cm": {"min": lower, "max": upper, "size": [upper[i] - lower[i] for i in range(3)]},
        "nanite": True,
        "single_material_slot": True,
        "texture_sizes": {role: list(texture_size(texture)) for role, texture in textures.items()},
    }
    return result


def import_and_build() -> dict:
    require_dir(ROOT)
    for folder in (STATIC_DEST, MATERIAL_DEST, TEXTURE_DEST):
        require_dir(folder)

    imported_assets = import_glb()
    meshes = [asset for asset in imported_assets if isinstance(asset, ue.StaticMesh)]
    textures_by_role: dict[str, object] = {}
    for asset in imported_assets:
        if not isinstance(asset, ue.Texture2D):
            continue
        role = texture_role(asset)
        if role and role not in textures_by_role:
            textures_by_role[role] = asset
    require(len(meshes) == 1, f"Well.glb: expected one StaticMesh, got {len(meshes)}")
    missing_roles = sorted(set(TEXTURE_PATHS) - set(textures_by_role))
    require(not missing_roles, f"Interchange did not import PBR roles: {missing_roles}")

    staged_mesh = meshes[0]
    enable_nanite(staged_mesh)
    require(int(staged_mesh.get_num_triangles(0)) >= 250_000,
            f"Staged mesh is not high-poly: {staged_mesh.get_num_triangles(0)} triangles")
    require(len(list(staged_mesh.static_materials)) == 1,
            "Well.glb must import as one primitive with one material slot")

    # Move the three source textures to stable, cook-visible names.
    final_textures = {}
    for role, path in TEXTURE_PATHS.items():
        delete_asset(path)
        staged_texture = textures_by_role[role]
        require(ASSET.rename_asset(staged_texture.get_path_name(), path),
                f"Cannot move {staged_texture.get_path_name()} -> {path}")
        final_textures[role] = ue.load_asset(path)
        require(isinstance(final_textures[role], ue.Texture2D), f"Missing renamed texture {path}")
    configure_textures(final_textures)

    material = create_material(final_textures)

    delete_asset(MESH_PATH)
    require(ASSET.rename_asset(staged_mesh.get_path_name(), MESH_PATH),
            f"Cannot move {staged_mesh.get_path_name()} -> {MESH_PATH}")
    mesh = ue.load_asset(MESH_PATH)
    require(isinstance(mesh, ue.StaticMesh), f"Missing renamed mesh {MESH_PATH}")
    mesh.set_material(0, material)
    enable_nanite(mesh)
    require(ASSET.save_loaded_asset(mesh, False), f"Cannot save {MESH_PATH}")

    # Staging must not remain cook-visible. Mesh and the three used textures
    # were moved above; any remaining import materials/textures are unused.
    if ASSET.does_directory_exist(STAGING):
        for leftover in all_assets_under(STAGING):
            try:
                ASSET.delete_asset(leftover.get_path_name())
            except Exception as error:
                print(f"ASH_CINEMATIC_HERO_CLEANUP_WARN {leftover.get_path_name()}: {error}", flush=True)
        if not ASSET.delete_directory(STAGING):
            print(f"ASH_CINEMATIC_HERO_CLEANUP_WARN unable to remove {STAGING}", flush=True)
    return verify_assets(source_report)


# Offline report is also the single source of truth for expected import bounds.
sys.path.insert(0, str(HERE))
from inspect_well_glb import inspect_glb  # noqa: E402

if not SOURCE.is_file():
    if VERIFY_ONLY:
        try:
            result = verify_assets(None)
        except Exception as error:
            print(f"ASH_CINEMATIC_HERO_VERIFY_FAILED {error}", flush=True)
            raise
        print("ASH_CINEMATIC_HERO_VERIFY_OK " + json.dumps(result, ensure_ascii=False), flush=True)
        raise SystemExit(0)
    print(f"ASH_CINEMATIC_HERO_SKIP missing source GLB: {SOURCE}", flush=True)
    print("Legacy well remains visible; no generated assets were touched.", flush=True)
    raise SystemExit(0)

source_report = inspect_glb(SOURCE)
require(source_report["counts"]["triangles"] == 300_000, "Expected exactly 300,000 source triangles")
require(source_report["counts"]["meshes"] == 1, "Expected one glTF mesh")
require(source_report["counts"]["primitives"] == 1, "Expected one glTF primitive")
require(source_report["counts"]["materials"] == 1, "Expected one glTF material")
require(source_report["material_health"][0]["double_sided"], "Expected a two-sided source material")
require(not source_report["material_health"][0]["problems"],
        "Source PBR health failed: " + "; ".join(source_report["material_health"][0]["problems"]))

if VERIFY_ONLY:
    result = verify_assets(source_report)
    print("ASH_CINEMATIC_HERO_VERIFY_OK " + json.dumps(result, ensure_ascii=False), flush=True)
    raise SystemExit(0)

result = import_and_build()
report = {
    "schema": 1,
    "source": str(SOURCE),
    "source_bytes": SOURCE.stat().st_size,
    "source_sha256": digest(SOURCE),
    "source_report": {
        "bounds_ue_cm": source_report["bounds_ue_cm"],
        "counts": source_report["counts"],
        "pivot": source_report["pivot"],
        "material_health": source_report["material_health"],
    },
    "assets": result,
}
REPORT.write_text(json.dumps(report, ensure_ascii=False, indent=2, sort_keys=True) + "\n", encoding="utf-8")
print("ASH_CINEMATIC_HERO_IMPORT_OK " + json.dumps(result, ensure_ascii=False), flush=True)
print(f"ASH_CINEMATIC_HERO_REPORT {REPORT}", flush=True)
