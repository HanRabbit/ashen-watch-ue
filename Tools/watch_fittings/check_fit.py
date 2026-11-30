"""Combine the fitted door geometry, its fixed oak rebate, masonry & hardware in the same sweep."""

from pathlib import Path
import sys, re, math, json
import numpy as np

root = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(root / "Tools/threshold_craft"))
import check_door_swing as c

fits, arris = c.native_fit()
doors = c.meshes(c.SOURCE / "doors/Doors.glb")
keeper, hw = c.latch()
code = (c.PRIVATE / "AshThresholdCraft.cpp").read_text()
results = {}
for name, ids in [
    ("Gate", ["gatehouse"]),
    ("Chapel", ["chapelFrontL", "chapelFrontR"]),
]:
    gate = name == "Gate"
    axis = 1 if gate else 0
    # From the two actual masonry faces, not the center of a door actor.
    planes = (-50, 0) if gate else (1300, 1350)
    n = "SM_AW_" + name + "Rebate"
    pos, yaw = re.search(
        r'MountStop\(TEXT\("' + n + r'"\), FVector\(([^)]+)\), (\d+)\)', code
    ).groups()
    rebate = c.transform(
        c.meshes(root / ("Saved/WatchFittings/art/" + n + ".glb"))[n],
        c.vector(pos),
        float(yaw),
    )
    scene = c.Surface(
        np.concatenate(
            (
                c.scene("gatehouse" if gate else "chapel"),
                rebate,
                keeper if gate else c.craft("ChapelArris") + arris,
            )
        )
    )
    for id_ in ids:
        _, yaw, _, pivot, scale, end = fits[id_]
        leaf = doors["SM_AW_Door_" + id_]
        if gate:
            leaf = np.concatenate(
                (leaf, hw, c.craft("GatehouseOak"), c.craft("GatehousePins"))
            )
        closed = c.transform(leaf, pivot, yaw, scale)
        a, b = closed[..., axis].min() - planes[0], planes[1] - closed[..., axis].max()
        assert min(a, b) > 0.1
        angles = np.linspace(0, end, 1 + math.ceil(abs(end) * 4))
        for t in angles:
            assert not scene.crosses(c.transform(leaf, pivot, yaw + t, scale)), (id_, t)
        results[id_] = {
            "sampled_poses": len(angles),
            "closed_clearance_to_both_wall_faces_cm": [round(a, 2), round(b, 2)],
        }
# Stair gate is a spike-topped iron grille, not a leaf in a stone arch. Check depth only.
meta = next(
    x
    for x in json.loads((c.SOURCE / "doors/doors.json").read_text())["doors"]
    if x["id"] == "gate"
)
leaf = c.transform(
    doors["SM_AW_Door_gate"], meta["actorLocationCm"], meta["closedYawDeg"]
)
frame = c.meshes(c.SOURCE / "day-props/DayProps.glb")["SM_AW_Prop_stairGateFrame"]
a, b = (
    leaf[..., 0].min() - frame[..., 0].min(),
    frame[..., 0].max() - leaf[..., 0].max(),
)
assert min(a, b) > 0
results["stair_grille"] = {
    "unchanged": True,
    "closed_clearance_to_frame_faces_cm": [round(a, 2), round(b, 2)],
}
print(json.dumps(results, indent=2))
