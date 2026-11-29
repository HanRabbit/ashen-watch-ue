"""Unreal PythonScript commandlet; idempotently seat only ThreePlayable scatter ISMs."""

import json
import os
from pathlib import Path

import unreal as ue

ROOT = Path(ue.Paths.project_dir()).resolve()
level = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
assert level.load_level("/Game/Maps/ThreePlayable")
world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
assert world.get_path_name() == "/Game/Maps/ThreePlayable.ThreePlayable"
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem).get_all_level_actors()
source = json.loads((ROOT / "SourceArt/three/instances/instances.json").read_text())
offsets = json.loads((ROOT / "Saved/ContactReview/scatter-offsets.json").read_text())
verify = os.environ.get("ASH_VERIFY_GROUND") == "1"
changes = []
for g in source["groups"]:
    key = g["key"]
    if key not in offsets:
        continue
    (actor,) = [a for a in actors if a.get_actor_label() == "Three_Scatter_" + key]
    (comp,) = actor.get_components_by_class(ue.InstancedStaticMeshComponent)
    rows = g["instances"]
    assert comp.get_instance_count() == len(rows) == len(offsets[key])
    for i, (row, dz) in enumerate(zip(rows, offsets[key])):
        if dz is None:
            continue
        tr = comp.get_instance_transform(i, world_space=True)
        p = tr.translation
        expected = row[13] * 100 + dz
        assert abs(p.x - row[12] * 100) < 0.02 and abs(p.y - row[14] * 100) < 0.02, (
            key,
            i,
            "instance no longer matches source",
        )
        if abs(p.z - expected) < 0.005:
            continue
        assert not verify and abs(p.z - row[13] * 100) < 0.02, (
            key,
            i,
            "unexpected vertical edit",
            p.z,
            expected,
        )
        tr.translation = ue.Vector(p.x, p.y, expected)
        changes.append((actor, comp, i, tr))
# Validate every actor before editing the map; one save, no changes to material/tint/order.
for actor, comp in {(a, c) for a, c, i, tr in changes}:
    actor.modify()
    comp.modify()
for actor, comp, i, tr in changes:
    assert comp.update_instance_transform(
        i, tr, world_space=True, mark_render_state_dirty=False, teleport=True
    )
if changes:
    assert level.save_current_level()
ue.log(
    f"ASH_GROUND_SCATTER_OK verify={verify} updated={len(changes)} checked={sum(dz is not None for rows in offsets.values() for dz in rows)}"
)
