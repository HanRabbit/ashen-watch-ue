"""Import only the watch fittings; -AshCheckFittings reads the packages in a fresh process."""

import json, hashlib
from pathlib import Path
import unreal as ue

A = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
ed = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem) or ue.get_default_object(
    ue.StaticMeshEditorSubsystem
)
mel = ue.MaterialEditingLibrary
root = "/Game/ThreePlayable/WatchFittings"
geo = root + "/Geometry"
surface = root + "/Finish"
source = (
    Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
    / "Saved/WatchFittings/art"
)
check = ue.SystemLibrary.parse_param(
    ue.SystemLibrary.get_command_line(), "AshCheckFittings"
)
slots = json.loads((source / "slots.json").read_text())
slots["SM_AW_SextonCasting"] = ["Casting"]
paths = {
    "AshMorningBell_Iron": "/Game/ThreePlayable/ThresholdCraft/Materials/MI_AW_Craft_ChapelStrap",
    "AshMorningBell_Timber": "/Game/ThreePlayable/ThresholdCraft/Materials/M_AW_Craft_GatehouseOak",
    "AshMorningBell_Rope": "/Game/ThreePlayable/MorningBell/Materials/M_AshMorningBell_Rope",
    "Casting": surface + "/M_AW_SextonCasting",
    "AshMorningBell_Inner": surface + "/M_AW_ReplyIron",
}


def require(ok, msg):
    if not ok:
        raise RuntimeError(msg)


def task(path, dest):
    t = ue.AssetImportTask()
    t.filename = str(path)
    t.destination_path = dest
    t.automated = True
    t.replace_existing = True
    t.save = False
    tools.import_asset_tasks([t])
    return t.get_objects()


def persist(obj):
    require(A.save_loaded_asset(obj, False), obj.get_path_name())


if not check:
    for dest in [geo, surface]:
        A.make_directory(dest)
    for prefix, matkey in [("Casting", "Casting"), ("Sheet", "AshMorningBell_Inner")]:
        textures = []
        for role in ["Color", "Normal", "ORM"]:
            name = "T_AW_" + prefix + "_" + role
            task(source / (name + ".png"), surface)
            t = A.load_asset(surface + "/" + name)
            require(isinstance(t, ue.Texture2D), name)
            t.set_editor_property("srgb", role == "Color")
            t.set_editor_property(
                "compression_settings",
                {
                    "Color": ue.TextureCompressionSettings.TC_DEFAULT,
                    "Normal": ue.TextureCompressionSettings.TC_NORMALMAP,
                    "ORM": ue.TextureCompressionSettings.TC_MASKS,
                }[role],
            )
            persist(t)
            textures.append(t)
        m = (
            A.load_asset(paths[matkey])
            if A.does_asset_exist(paths[matkey])
            else tools.create_asset(
                paths[matkey].rsplit("/", 1)[1],
                surface,
                ue.Material,
                ue.MaterialFactoryNew(),
            )
        )
        for i, (sampler, pins) in enumerate(
            [
                ("COLOR", [("RGB", "BASE_COLOR")]),
                ("NORMAL", [("RGB", "NORMAL")]),
                ("MASKS", [("G", "ROUGHNESS"), ("B", "METALLIC")]),
            ]
        ):
            node = next(
                (
                    x
                    for x in mel.get_material_expressions(m)
                    if isinstance(x, ue.MaterialExpressionTextureSample)
                    and x.texture == textures[i]
                ),
                None,
            ) or mel.create_material_expression(
                m, ue.MaterialExpressionTextureSample, -480, i * 250
            )
            node.texture = textures[i]
            node.sampler_type = getattr(
                ue.MaterialSamplerType, "SAMPLERTYPE_" + sampler
            )
            for pin, prop in pins:
                require(
                    mel.connect_material_property(
                        node, pin, getattr(ue.MaterialProperty, "MP_" + prop)
                    ),
                    prop,
                )
        mel.recompile_material(m)
        persist(m)
# Verify saved texture references and data interpretation in the read-only run as well.
for prefix, key in [("Casting", "Casting"), ("Sheet", "AshMorningBell_Inner")]:
    material = A.load_asset(paths[key])
    require(isinstance(material, ue.Material), key)
    for prop, role, mode in [
        ("BASE_COLOR", "Color", "TC_DEFAULT"),
        ("NORMAL", "Normal", "TC_NORMALMAP"),
        ("ROUGHNESS", "ORM", "TC_MASKS"),
        ("METALLIC", "ORM", "TC_MASKS"),
    ]:
        node = mel.get_material_property_input_node(
            material, getattr(ue.MaterialProperty, "MP_" + prop)
        )
        expected = A.load_asset(f"{surface}/T_AW_{prefix}_{role}")
        require(
            isinstance(expected, ue.Texture2D)
            and isinstance(node, ue.MaterialExpressionTextureSample)
            and node.texture == expected,
            prefix + " " + prop,
        )
        require(
            expected.get_editor_property("srgb") == (role == "Color")
            and expected.get_editor_property("compression_settings")
            == getattr(ue.TextureCompressionSettings, mode),
            prefix + " " + role,
        )
for name, names in slots.items():
    dst = geo + "/" + name
    digest = hashlib.sha256((source / (name + ".glb")).read_bytes()).hexdigest()
    previous = A.load_asset(dst) if A.does_asset_exist(dst) else None
    if not check and (
        not previous or A.get_metadata_tag(previous, "WatchFittingSource") != digest
    ):
        objs = task(source / (name + ".glb"), "/Game/__AWWatchFittingImport")
        mesh = next((x for x in objs if isinstance(x, ue.StaticMesh)), None)
        require(
            mesh and mesh.get_name() == name, str([x.get_path_name() for x in objs])
        )
        actual = [str(s.material_slot_name) for s in mesh.static_materials]
        require(len(actual) == len(names), f"{name}: {actual} != {names}")
        for i, slot in enumerate(actual):
            key = slot if len(names) > 1 else names[0]
            require(key in names, slot)
            mesh.set_material(i, A.load_asset(paths[key]))
        if ed.get_simple_collision_count(mesh):
            ed.remove_collisions(mesh)
        if previous:
            previous.set_editor_property(
                "static_materials", list(mesh.static_materials)
            )
            require(ed.set_lod_from_static_mesh(previous, 0, mesh, 0, True) == 0, dst)
            mesh = previous
        else:
            require(A.rename_asset(mesh.get_path_name(), dst), dst)
        A.set_metadata_tag(mesh, "WatchFittingSource", digest)
        persist(mesh)
    m = A.load_asset(dst)
    require(
        m and A.get_metadata_tag(m, "WatchFittingSource") == digest,
        name + " source hash",
    )
    if not check and m.get_editor_property("nanite_settings").enabled:
        ns = m.get_editor_property("nanite_settings").copy()
        ns.enabled = False
        ed.set_nanite_settings(m, ns, True)
        persist(m)
    require(
        not m.get_editor_property("nanite_settings").enabled
        and ed.get_simple_collision_count(m) == 0,
        name + " must stay visual only",
    )
    m = A.load_asset(dst)
    require(
        isinstance(m, ue.StaticMesh)
        and m.get_num_triangles(0) > 100
        and m.get_num_sections(0) == len(names),
        name,
    )
    require(
        {m.get_material(i).get_path_name().split(".")[0] for i in range(len(names))}
        == {paths[n] for n in names},
        name + " bindings",
    )
    ue.log("ASH_FITTING " + name + " tris=" + str(m.get_num_triangles(0)))
if not check:
    # Interchange may have made a few plain source materials beside each GLB;
    # none are used by the verified mesh slots. Only remove known placeholder imports.
    for path in A.list_assets(
        "/Game/__AWWatchFittingImport", recursive=True, include_folder=False
    ):
        asset = A.load_asset(path)
        if (
            isinstance(asset, ue.MaterialInterface)
            and asset.get_name() in paths
            and asset.get_name() != "Casting"
        ):
            A.delete_asset(path)
ue.log("ASH_FITTINGS_OK verified=" + str(len(slots)))
