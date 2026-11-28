"""Replace only LOD0 of the live visual Nanite mesh. Do not replace the actor or its collision."""

import json
from pathlib import Path
import unreal as u

u.load_module("StaticMeshEditor")
A = u.EditorAssetLibrary
sub = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
root = Path(u.Paths.project_dir()).resolve()
art = root / "Saved/SurfaceDepth"
report = json.loads((art / "mesh.json").read_text())
name = "SM_AW_Scene_Architecture_OpaqueNanite"
mesh = u.load_asset("/Game/ThreePlayable/Scene/Nanite/" + name)
orig_slots = [s.material_interface for s in mesh.static_materials]
by_name = {m.get_name(): m for m in orig_slots}
assert mesh.get_editor_property("nanite_settings").enabled and len(by_name) == len(
    orig_slots
)
assert set(by_name) == set(report["material_names"])
old_build = sub.get_lod_build_settings(mesh, 0)
before = mesh.get_num_triangles(0)
original_bounds = mesh.get_bounding_box()
# The low-frequency GI shell is the previous opaque geometry (same render materials and windows).
# Keep it independently; a new square centimetre of chipped mortar must not rebake the whole
# castle's software-Lumen coverage or black out the other side of the nave.
proxy_path = "/Game/ThreePlayable/Scene/SurfaceDepth/SM_AW_Architecture_IndirectProxy"
if not A.does_asset_exist(proxy_path):
    assert abs(before - report["opaque_triangles_before_after"][0]) < 15, (
        "Rebuild original section split before preparing the first GI proxy."
    )
    assert A.duplicate_asset(mesh.get_path_name().split(".")[0], proxy_path)
proxy = A.load_asset(proxy_path)
assert A.save_loaded_asset(proxy, False)
assert abs(proxy.get_num_triangles(0) - report["opaque_triangles_before_after"][0]) < 15
assert [s.material_interface for s in proxy.static_materials] == orig_slots
staging = "/Game/__SurfaceDepthStaging"
assert not A.does_directory_exist(staging) or not A.list_assets(
    staging, recursive=True
), "unexpected nonempty temporary import folder"
t = u.AssetImportTask()
t.filename = str(art / "AW_DepthSurface.glb")
t.destination_path = staging
t.automated = True
t.save = False
u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
meshes = [o for o in t.get_objects() if isinstance(o, u.StaticMesh)]
if not meshes:
    meshes = [
        o
        for s in A.list_assets(staging, recursive=True)
        if isinstance(o := A.load_asset(s), u.StaticMesh)
    ]
assert len(meshes) == 1, meshes
src = meshes[0]
slot_names = [s.material_interface.get_name() for s in src.static_materials]
assert set(slot_names) == set(by_name), slot_names
for i, key in enumerate(slot_names):
    src.set_material(i, by_name[key])
# SetLodFromStaticMesh copies build settings too. Match to the actual renderer before copying.
sub.set_lod_build_settings(src, 0, old_build)
assert sub.set_lod_from_static_mesh(mesh, 0, src, 0, True) == 0
assert [s.material_interface for s in mesh.static_materials] == orig_slots
assert mesh.get_editor_property("nanite_settings").enabled
bounds = mesh.get_bounding_box()
assert (bounds.min - original_bounds.min).length() < 0.2 and (
    bounds.max - original_bounds.max
).length() < 0.2
expected = report["opaque_triangles_before_after"][1]
actual = mesh.get_num_triangles(0)
assert expected * 0.99 <= actual <= expected, (expected, actual)
assert A.save_loaded_asset(mesh, False)
assert A.delete_directory(staging)
(art / "import.json").write_text(
    json.dumps(
        dict(
            lod0=actual,
            expected=expected,
            previous_live_lod0=before,
            nanite=True,
            material_slots=[m.get_path_name() for m in orig_slots],
            render_asset=mesh.get_path_name(),
        ),
        indent=2,
    )
    + "\n"
)
u.log(
    "ASH_SCAN_RELIEF_IMPORTED lod0=%d expected=%d slots=%d original_collision_unmodified=1"
    % (actual, expected, len(orig_slots))
)
