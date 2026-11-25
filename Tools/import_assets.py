#!/usr/bin/env python3
"""Import textures + meshes and SAVE them (MCP creates assets in memory only; save_assets persists)."""
import sys, glob, os
sys.path.insert(0, __file__.rsplit("/", 1)[0])
import mcp

mcp.connect()
TX = "editor_toolset.toolsets.texture.TextureTools"
SMT = "editor_toolset.toolsets.static_mesh.StaticMeshTools"
OB = "editor_toolset.toolsets.object.ObjectTools"
AT = "editor_toolset.toolsets.asset.AssetTools"
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))


def call(ts, tool, args):
    t, err = mcp.call(ts, tool, args)
    if err:
        raise SystemExit(f"{tool} failed: {t[:500]}")
    return mcp.unwrap(t)


saved = []
for t in sorted({os.path.basename(f).rsplit("_", 1)[0] for f in glob.glob(f"{ROOT}/SourceArt/textures/*_diff.jpg")}):
    for slot in ("diff", "nor", "arm"):
        asset = f"T_{t}_{slot}"
        ref = f"/Game/Textures/{t}/{asset}"
        if not call(AT, "exists", {"path": ref}):
            call(TX, "import_file", {"folder_path": f"/Game/Textures/{t}", "asset_name": asset,
                                      "source_file": f"{ROOT}/SourceArt/textures/{t}_{slot}.jpg"})
        inst = {"refPath": f"{ref}.{asset}"}
        if slot == "nor":
            call(OB, "set_properties", {"instance": inst, "values": '{"CompressionSettings":"TC_Normalmap","SRGB":false}'})
        elif slot == "arm":
            call(OB, "set_properties", {"instance": inst, "values": '{"CompressionSettings":"TC_Masks","SRGB":false}'})
        saved.append(ref)
    print("textures", t)

for f in sorted(glob.glob(f"{ROOT}/SourceArt/meshes/*.fbx")):
    name = "SM_" + "".join(p.capitalize() for p in os.path.basename(f)[:-4].split("_"))
    ref = f"/Game/Meshes/{name}"
    if not call(AT, "exists", {"path": ref}):
        call(SMT, "import_file", {"folder_path": "/Game/Meshes", "asset_name": name, "source_file": f,
                                  "import_materials": False, "import_textures": False, "combine_meshes": True})
    saved.append(ref)
    print("mesh", name)

print("saving", len(saved), call(AT, "save_assets", {"asset_paths": saved}))
