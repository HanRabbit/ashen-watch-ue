"""Import only /Game/ThreePlayable/Film assets.

Run independently of the game module through UnrealEditor-Cmd:
  UnrealEditor-Cmd AshFilmImport.uproject -run=pythonscript \
    -script=Tools/ash_film/import_assets.py -unattended -NullRHI -NoSourceControl

The script never loads or saves a map. It creates/replaces the four 16^3 LUT
atlases and the procedural film-grain texture, configures them for UE's
ColorGradingLUT/FilmGrain samplers, saves them, and reads their properties back.
"""
from __future__ import annotations

import hashlib
import json
from pathlib import Path

import unreal as ue

ROOT = Path(__file__).resolve().parent
GENERATED = ROOT / "generated"
MANIFEST = GENERATED / "manifest.json"
DEST = "/Game/ThreePlayable/Film/Textures"
PHASES = ("Morning", "Day", "Dusk", "Night")

EDITOR = ue.EditorAssetLibrary
ASSET_TOOLS = ue.AssetToolsHelpers.get_asset_tools()


def require(condition: bool, message: str) -> None:
    if not condition:
        raise RuntimeError(message)


def verify_generated_file(record: dict) -> Path:
    path = GENERATED / record["path"]
    require(path.is_file(), f"missing generated file: {path}")
    sha = hashlib.sha256(path.read_bytes()).hexdigest()
    require(sha == record["sha256"], f"generated file hash mismatch: {path}")
    return path


def import_png(src: Path, name: str) -> ue.Texture2D:
    task = ue.AssetImportTask()
    task.set_editor_property("filename", str(src))
    task.set_editor_property("destination_path", DEST)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    ASSET_TOOLS.import_asset_tasks([task])
    paths = [str(path) for path in task.get_editor_property("imported_object_paths")]
    require(bool(paths), f"import returned no object path: {name}")
    texture = ue.load_asset(paths[0])
    require(isinstance(texture, ue.Texture2D), f"{name} did not import as Texture2D")
    return texture


def configure_lut(texture: ue.Texture2D) -> None:
    texture.set_editor_property("lod_group", ue.TextureGroup.TEXTUREGROUP_COLOR_LOOKUP_TABLE)
    texture.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_DEFAULT)
    texture.set_editor_property("mip_gen_settings", ue.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("filter", ue.TextureFilter.TF_BILINEAR)
    texture.set_editor_property("address_x", ue.TextureAddress.TA_CLAMP)
    texture.set_editor_property("address_y", ue.TextureAddress.TA_CLAMP)
    texture.set_editor_property("never_stream", True)
    texture.set_editor_property("virtual_texture_streaming", False)


def configure_grain(texture: ue.Texture2D) -> None:
    texture.set_editor_property("lod_group", ue.TextureGroup.TEXTUREGROUP_CINEMATIC)
    texture.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_HDR)
    texture.set_editor_property("mip_gen_settings", ue.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("filter", ue.TextureFilter.TF_BILINEAR)
    texture.set_editor_property("address_x", ue.TextureAddress.TA_WRAP)
    texture.set_editor_property("address_y", ue.TextureAddress.TA_WRAP)
    texture.set_editor_property("never_stream", True)
    texture.set_editor_property("virtual_texture_streaming", False)


def verify_texture(texture: ue.Texture2D, width: int, height: int, lut: bool) -> None:
    size_x = texture.blueprint_get_size_x()
    size_y = texture.blueprint_get_size_y()
    require(size_x == width and size_y == height,
            f"{texture.get_path_name()} is {size_x}x{size_y}, expected {width}x{height}")
    require(texture.get_editor_property("srgb") is False, f"{texture.get_path_name()} must be linear/sRGB-off")
    require(texture.get_editor_property("mip_gen_settings") == ue.TextureMipGenSettings.TMGS_NO_MIPMAPS,
            f"{texture.get_path_name()} must not generate mips")
    group = texture.get_editor_property("lod_group")
    if lut:
        require(group == ue.TextureGroup.TEXTUREGROUP_COLOR_LOOKUP_TABLE,
                f"{texture.get_path_name()} is not in the ColorLookupTable group")
    else:
        require(group == ue.TextureGroup.TEXTUREGROUP_CINEMATIC,
                f"{texture.get_path_name()} is not in the Cinematic group")


def main() -> None:
    require(MANIFEST.is_file(), f"missing manifest: {MANIFEST}")
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    require(manifest.get("ueLutSize") == 16, "manifest does not describe UE 16^3 LUTs")

    imported: list[str] = []
    for phase in PHASES:
        record = manifest["assets"]["lut16"][phase]
        src = verify_generated_file(record)
        name = f"T_AshFilmLUT_{phase}"
        texture = import_png(src, name)
        configure_lut(texture)
        require(EDITOR.save_loaded_asset(texture, False), f"failed to save {name}")
        verify_texture(texture, int(record["width"]), int(record["height"]), True)
        imported.append(texture.get_path_name())
        ue.log(f"ASH_FILM_LUT_OK {texture.get_path_name()}")

    grain_record = manifest["assets"]["grain"]
    grain_src = verify_generated_file(grain_record)
    grain = import_png(grain_src, "T_AshFilmGrain")
    configure_grain(grain)
    require(EDITOR.save_loaded_asset(grain, False), "failed to save T_AshFilmGrain")
    verify_texture(grain, int(grain_record["width"]), int(grain_record["height"]), False)
    imported.append(grain.get_path_name())
    ue.log(f"ASH_FILM_GRAIN_OK {grain.get_path_name()}")

    expected = {f"{DEST}/T_AshFilmLUT_{phase}.T_AshFilmLUT_{phase}" for phase in PHASES}
    expected.add(f"{DEST}/T_AshFilmGrain.T_AshFilmGrain")
    require(set(imported) == expected, "unexpected imported object set")
    ue.log("ASH_FILM_IMPORT_OK " + json.dumps(sorted(imported)))


if __name__ == "__main__":
    main()
