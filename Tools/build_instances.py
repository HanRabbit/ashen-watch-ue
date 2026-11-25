#!/usr/bin/env python3
"""Create material instances for each scanned surface (M_PBRSurface / M_PBRSurfaceWall parents)."""
import sys
sys.path.insert(0, __file__.rsplit("/", 1)[0])
import mcp

mcp.connect()
MI = "editor_toolset.toolsets.material_instance.MaterialInstanceTools"
AT = "editor_toolset.toolsets.asset.AssetTools"
OB = "editor_toolset.toolsets.object.ObjectTools"


def call(ts, tool, args):
    t, err = mcp.call(ts, tool, args)
    if err:
        raise SystemExit(f"{tool} failed: {t[:500]}")
    return mcp.unwrap(t)


# name -> (parent, texture set, metres per repeat, tint rgb, roughness scale)
SURFACES = {
    "MI_Flagstone": ("M_PBRSurface", "monastery_stone_floor", 2.4, (0.50, 0.50, 0.52), 1.0),
    "MI_CastleWall": ("M_PBRSurfaceWall", "castle_wall_varriation", 3.0, (0.62, 0.62, 0.64), 1.0),
    "MI_RoofSlate": ("M_PBRSurface", "roof_slates_02", 2.0, (0.55, 0.57, 0.60), 1.0),
    "MI_Oak": ("M_PBRSurface", "medieval_wood", 1.6, (0.55, 0.45, 0.38), 1.0),
    "MI_Mud": ("M_PBRSurface", "brown_mud_leaves_01", 2.0, (0.55, 0.50, 0.46), 1.0),
}
for name, (parent, ts, tile, tint, rs) in SURFACES.items():
    path = f"/Game/Materials/{name}"
    if call(AT, "exists", {"path": path}):
        call(AT, "delete", {"path": path})
    inst = call(MI, "create", {"folder_path": "/Game/Materials", "asset_name": name,
                               "parent": {"refPath": f"/Game/Materials/{parent}.{parent}"}})
    inst = inst if isinstance(inst, dict) else {"refPath": f"{path}.{name}"}
    # Parameters are only used when flagged as overridden; set_*_parameter alone left the parent's empty default in effect.
    for pname in ("BaseColor", "Normal", "ARM", "TilingMeters", "RoughnessScale", "Tint"):
        call(MI, "set_parameter_override", {"instance": inst, "name": pname, "override": True})
    for pname, slot in (("BaseColor", "diff"), ("Normal", "nor"), ("ARM", "arm")):
        call(MI, "set_texture_parameter", {"instance": inst, "name": pname,
                                           "value": {"refPath": f"/Game/Textures/{ts}/T_{ts}_{slot}.T_{ts}_{slot}"}})
    call(MI, "set_scalar_parameter", {"instance": inst, "name": "TilingMeters", "value": tile})
    call(MI, "set_scalar_parameter", {"instance": inst, "name": "RoughnessScale", "value": rs})
    call(MI, "set_vector_parameter", {"instance": inst, "name": "Tint",
                                      "value": {"r": tint[0], "g": tint[1], "b": tint[2], "a": 1.0}})
    print("ok", name)
call(AT, "save_assets", {"asset_paths": ["/Game/Materials/M_PBRSurface", "/Game/Materials/M_PBRSurfaceWall"] + [f"/Game/Materials/{n}" for n in SURFACES]})
print("saved materials")
