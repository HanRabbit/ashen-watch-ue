#!/usr/bin/env python3
"""Build /Game/Materials/M_PBRSurface through MCP: world-aligned PBR with parameters.

Parameters (material instances only swap textures / numbers):
  BaseColor, Normal, ARM (R=AO, G=Roughness, B=Metallic)   Texture2D
  TilingMeters   metres per texture repeat (UV = WorldXY[cm] / (TilingMeters*100))
  Tint           colour multiplier on BaseColor
  RoughnessScale scalar on the ARM green channel
UV is world-space XY for floors; walls use a second material instance parent (M_PBRSurfaceWall) that projects on XZ/YZ.
"""
import sys
sys.path.insert(0, __file__.rsplit("/", 1)[0])
import mcp

mcp.connect()
MT = "editor_toolset.toolsets.material.MaterialTools"
OB = "editor_toolset.toolsets.object.ObjectTools"
FOLDER = "/Game/Materials"


def call(ts, tool, args):
    t, err = mcp.call(ts, tool, args)
    if err:
        raise SystemExit(f"{tool} failed: {t[:600]}")
    return mcp.unwrap(t)


def build(name, plane):
    import time
    """plane: 'XY' (floor) | 'XZ' (wall facing +/-Y)"""
    mat = {"refPath": f"{FOLDER}/{name}.{name}"}
    AT = "editor_toolset.toolsets.asset.AssetTools"
    pkg = mat["refPath"].split(".")[0]
    if call(AT, "exists", {"path": pkg}):
        call(AT, "delete", {"path": pkg})
    call(MT, "create_material", {"folder_path": FOLDER, "asset_name": name})

    def add(cls, x, y, props=None):
        e = call(MT, "add_expression", {"material_or_function": mat, "expression_class": {"refPath": "/Script/Engine.MaterialExpression" + cls}, "x": x, "y": y})
        if props:
            call(OB, "set_properties", {"instance": e, "values": __import__("json").dumps(props)})
        return e

    def link(a, ao, b, bi):
        call(MT, "connect_expressions", {"from_expression": a, "from_output_name": ao, "to_expression": b, "to_input_name": bi})

    wp = add("WorldPosition", -1400, 0)
    tile = add("ScalarParameter", -1400, 200, {"ParameterName": "TilingMeters", "DefaultValue": 2.4})
    hund = add("Constant", -1200, 260, {"R": 100.0})
    cm = add("Multiply", -1000, 220)
    link(tile, "", cm, "A"); link(hund, "", cm, "B")
    # pick the two world axes
    mask = add("ComponentMask", -1200, 0, {"R": True, "G": plane == "XY", "B": plane == "XZ", "A": False})
    link(wp, "XYZ", mask, "None")
    uv = add("Divide", -800, 80)
    link(mask, "", uv, "A"); link(cm, "", uv, "B")

    def tex(pname, y):
        t = add("TextureSampleParameter2D", -500, y, {"ParameterName": pname})
        link(uv, "", t, "UVs")
        return t

    base, nrm, arm = tex("BaseColor", -200), tex("Normal", 100), tex("ARM", 400)
    tint = add("VectorParameter", -500, -400, {"ParameterName": "Tint", "DefaultValue": {"R": 1, "G": 1, "B": 1, "A": 1}})
    col = add("Multiply", -150, -200)
    link(base, "RGB", col, "A"); link(tint, "", col, "B")
    rs = add("ScalarParameter", -500, 650, {"ParameterName": "RoughnessScale", "DefaultValue": 1.0})
    rough = add("Multiply", -150, 480)
    link(arm, "G", rough, "A"); link(rs, "", rough, "B")

    call(MT, "connect_to_output", {"expression": col, "output_name": "", "material_property": "MP_BaseColor"})
    call(MT, "connect_to_output", {"expression": nrm, "output_name": "RGB", "material_property": "MP_Normal"})
    call(MT, "connect_to_output", {"expression": rough, "output_name": "", "material_property": "MP_Roughness"})
    call(MT, "connect_to_output", {"expression": arm, "output_name": "R", "material_property": "MP_AmbientOcclusion"})
    call(MT, "connect_to_output", {"expression": arm, "output_name": "B", "material_property": "MP_Metallic"})
    call(MT, "recompile", {"material_or_function": mat})
    print("built", name)


build("M_PBRSurface", "XY")
build("M_PBRSurfaceWall", "XZ")
