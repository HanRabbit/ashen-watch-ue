"""Rebuild surface-cache coverage of the detailed castle (leave the SW proxy untouched)."""

import unreal as u

u.load_module("StaticMeshEditor")

meshes = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
# The import groups contain multiple rooms / storeys, not one wall per mesh.
for group, budget in (("Architecture", 96), ("Floors", 48)):
    mesh = u.load_asset(
        f"/Game/ThreePlayable/Scene/Nanite/SM_AW_Scene_{group}_OpaqueNanite"
    )
    settings = meshes.get_lod_build_settings(mesh, 0)
    old = settings.max_lumen_mesh_cards
    if old != budget:
        settings.max_lumen_mesh_cards = budget
        meshes.set_lod_build_settings(mesh, 0, settings)
        assert u.EditorAssetLibrary.save_loaded_asset(mesh, False)
    assert meshes.get_lod_build_settings(mesh, 0).max_lumen_mesh_cards == budget
    u.log(f"ASH_CONTACT_CARDS {group} {old} -> {budget}")
