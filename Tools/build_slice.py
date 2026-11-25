#!/usr/bin/env python3
"""Spawn the lighting/sky rig and the slice's floor into /Game/Maps/Blockout."""
import json, sys
sys.path.insert(0, __file__.rsplit("/", 1)[0])
import mcp

mcp.connect()
SC = "editor_toolset.toolsets.scene.SceneTools"
OB = "editor_toolset.toolsets.object.ObjectTools"
AC = "editor_toolset.toolsets.actor.ActorTools"


def call(ts, tool, args, soft=False):
    t, err = mcp.call(ts, tool, args)
    if err:
        if soft:
            return None
        raise SystemExit(f"{tool} failed: {t[:500]}")
    return mcp.unwrap(t)


def spawn(cls, name, loc=(0, 0, 0), rot=(0, 0, 0), module="Engine"):
    return call(SC, "add_to_scene_from_class", {
        "actor_type": {"refPath": f"/Script/{module}.{cls}"}, "name": name,
        "xform": {"location": dict(zip("xyz", loc)), "rotation": dict(zip(("pitch", "yaw", "roll"), rot))}})


def props(actor, **kw):
    call(OB, "set_properties", {"instance": actor, "values": json.dumps(kw)})


def clear(names):
    found = call(SC, "find_actors", {"name": "", "tag": "", "collision_channels": []}, soft=True) or []
    for a in found:
        p = a["refPath"] if isinstance(a, dict) else str(a)
        if any(p.split(".")[-1].startswith(n) or (":" in p and p.split(":")[-1].startswith(n)) for n in names):
            call(SC, "remove_from_scene", {"actor": {"refPath": p}}, soft=True)



def S2U(x, y, z):
    """sim metres (x east, z north, y up) -> UE cm. Matches the Blender FBX import: X = east, Y = -north (south), Z = up."""
    return (x * 100.0, -z * 100.0, y * 100.0)


def find(prefix):
    for a in call(SC, "find_actors", {"name": "", "tag": "", "collision_channels": []}) or []:
        if a["refPath"].split(".")[-1].startswith(prefix):
            return a
    return None


def ensure(cls, label, loc=(0, 0, 0), rot=(0, 0, 0)):
    a = find(cls)
    return a or spawn(cls, label, loc, rot)


# ---- sky / light rig -------------------------------------------------------------------
ensure("SkyAtmosphere", "SkyAtmo"); ensure("VolumetricCloud", "CloudsMain")
sky = ensure("SkyLight", "SkyLightMain", (0, 0, 800))
sun = ensure("DirectionalLight", "Sun", (0, 0, 1000), (-38, 205, 0))
fog = ensure("ExponentialHeightFog", "FogMain", (0, 0, 0))
post = ensure("PostProcessVolume", "PostMain")
props(post, bUnbound=True)

# ---- courtyard floor -----------------------------------------------------------------------
for old in [a for a in (call(SC, "find_actors", {"name": "", "tag": "", "collision_channels": []}) or []) if "Floor_" in a["refPath"]]:
    call(SC, "remove_from_scene", {"actor": old}, soft=True)
floor = call(SC, "add_to_scene_from_asset", {"asset_path": "/Game/Meshes/SM_CourtyardFloor", "name": "Floor_Court",
                                            "xform": {"location": {"x": 0, "y": 0, "z": 0}, "rotation": {"pitch": 0, "yaw": 0, "roll": 0},
                                                      "scale": {"x": 1, "y": 1, "z": 1}}})
print("floor", floor)
