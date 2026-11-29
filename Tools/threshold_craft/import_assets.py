"""Run via UnrealEditor-Cmd Python commandlet after build_geometry.py."""
from hashlib import sha256
import json
from pathlib import Path

import unreal as ue

PROJECT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
WORK = PROJECT / 'Saved/ThresholdCraft'
ROOT = '/Game/ThreePlayable/ThresholdCraft'
MATERIALS = ROOT + '/Materials'
GEOMETRY = ROOT + '/Geometry'
ASSETS = ue.EditorAssetLibrary
EDIT = ue.MaterialEditingLibrary
TOOLS = ue.AssetToolsHelpers.get_asset_tools()
IRON_SOURCE = '/Game/ThreePlayable/Doors/Materials/AW_Door_'
STONE = '/Game/ThreePlayable/Scene/Textures/Cinematic/stone_pavers/T_stone_pavers'
OAK = '/Game/Textures/medieval_wood/T_medieval_wood'


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def load(path, asset_type):
    asset = ASSETS.load_asset(path)
    require(isinstance(asset, asset_type), f'{path}: expected {asset_type.__name__}')
    return asset


def save(asset):
    require(ASSETS.save_loaded_asset(asset, False), f'Cannot save {asset.get_path_name()}')


def scan(prefix):
    base, normal, arm = [load(prefix + '_' + suffix, ue.Texture2D) for suffix in ('diff', 'nor', 'arm')]
    require(base.srgb and not normal.srgb and not arm.srgb, f'{prefix}: wrong texture colour space')
    require(normal.compression_settings == ue.TextureCompressionSettings.TC_NORMALMAP,
            f'{prefix}: expected normal-map compression')
    return base, normal, arm


def make_scan_material(name, textures, tint, normal_strength, roughness_min, roughness_span, specular):
    path = MATERIALS + '/' + name
    if ASSETS.does_asset_exist(path):
        material = load(path, ue.Material)
        EDIT.delete_all_material_expressions(material)
    else:
        material = TOOLS.create_asset(name, MATERIALS, ue.Material, ue.MaterialFactoryNew())
        require(material, f'Cannot create {path}')
    material.set_editor_property('tangent_space_normal', True)

    def node(kind, x, y, **properties):
        result = EDIT.create_material_expression(material, getattr(ue, 'MaterialExpression' + kind), x, y)
        require(result, f'Cannot create {kind} in {name}')
        for key, value in properties.items():
            result.set_editor_property(key, value)
        return result

    def connect(source, target, pin, output=''):
        require(EDIT.connect_material_expressions(source, output, target, pin), f'{name}: cannot connect {pin}')

    def output(source, prop, channel=''):
        require(EDIT.connect_material_property(source, channel, getattr(ue.MaterialProperty, 'MP_' + prop)),
                f'{name}: cannot connect {prop}')

    def tex(texture, sampler, y):
        return node('TextureSample', -950, y, texture=texture,
                    sampler_type=getattr(ue.MaterialSamplerType, 'SAMPLERTYPE_' + sampler))

    base = tex(textures[0], 'COLOR', -440)
    normal = tex(textures[1], 'NORMAL', -170)
    arm = tex(textures[2], 'MASKS', 170)
    base_tint = node('Constant3Vector', -680, -450, constant=ue.LinearColor(*tint, 1.0))
    normal_mix = node('Constant3Vector', -680, -130,
                      constant=ue.LinearColor(normal_strength, normal_strength, 1., 1.))
    color = node('Multiply', -420, -440)
    connect(base, color, 'A', 'RGB')
    connect(base_tint, color, 'B')
    output(color, 'BASE_COLOR')
    # BC5 normal samples already decode to signed tangent space. Preserve the
    # texture's existing convention, including any flip set on the texture.
    strength = node('Multiply', -420, -170)
    connect(normal, strength, 'A', 'RGB')
    connect(normal_mix, strength, 'B')
    unit = node('Normalize', -200, -170)
    connect(strength, unit, '')
    output(unit, 'NORMAL')
    rough_scaled = node('Multiply', -440, 140, const_b=roughness_span)
    rough = node('Add', -220, 140, const_b=roughness_min)
    connect(arm, rough_scaled, 'A', 'G')
    connect(rough_scaled, rough, 'A')
    output(rough, 'ROUGHNESS')
    output(arm, 'AMBIENT_OCCLUSION', 'R')
    output(node('Constant', -220, 280, r=specular), 'SPECULAR')
    EDIT.recompile_material(material)
    save(material)
    return material


def make_iron(name, source, roughness, normal_strength, metalness):
    path = MATERIALS + '/' + name
    params = {str(key) for key in EDIT.get_scalar_parameter_names(source)}
    values = {'RoughnessFactor': roughness, 'NormalScale': normal_strength, 'MetallicFactor': metalness}
    require(set(values) <= params, f'{source.get_name()}: original glTF parameters changed')
    if ASSETS.does_asset_exist(path):
        material = load(path, ue.MaterialInstanceConstant)
    else:
        material = TOOLS.create_asset(name, MATERIALS, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
        require(material, f'Cannot create {path}')
    EDIT.set_material_instance_parent(material, source)
    for key, value in values.items():
        EDIT.set_material_instance_scalar_parameter_value(material, key, value)
    EDIT.update_material_instance(material)
    for key, value in values.items():
        actual = EDIT.get_material_instance_scalar_parameter_value(material, key)
        require(abs(actual - value) < 1e-4, f'{name}: {key} read back as {actual}, expected {value}')
    save(material)
    return material


def verify_mesh(mesh, name, record, mesh_editor):
    require(not mesh.get_editor_property('nanite_settings').enabled, f'{name}: unexpected Nanite settings')
    require(mesh_editor.get_simple_collision_count(mesh) == 0, f'{name}: unexpected simple collision')
    require(mesh.get_num_triangles(0) == record['triangles'], f'{name}: triangle count changed during import')
    require(len(mesh.static_materials) == mesh.get_num_sections(0) == 1, f'{name}: expected one material section')
    bounds = mesh.get_bounding_box()
    for vertex, expected in zip((bounds.min, bounds.max), record['bounds_m']):
        x, y, z = expected
        require(max(abs(vertex.x-x*100), abs(vertex.y-z*100), abs(vertex.z-y*100)) < .1,
                f'{name}: imported bounds differ from the hinge/masonry coordinate contract')


def import_mesh(name, record, material, mesh_editor):
    source = WORK / (name + '.glb')
    path = GEOMETRY + '/' + name
    require(sha256(source.read_bytes()).hexdigest() == record['sha256'], f'{source}: regenerate source manifest')
    old_mesh = load(path, ue.StaticMesh) if ASSETS.does_asset_exist(path) else None
    already_imported = old_mesh and ASSETS.get_metadata_tag(old_mesh, 'AshThresholdCraftSHA256') == record['sha256']
    mesh = old_mesh
    if not already_imported:
        task = ue.AssetImportTask()
        task.filename = str(source)
        task.destination_path = '/Game/__ThresholdCraftImport'
        task.automated = True
        task.replace_existing = True
        task.replace_existing_settings = True
        task.save = False
        TOOLS.import_asset_tasks([task])
        meshes = [asset for asset in task.get_objects() if isinstance(asset, ue.StaticMesh)]
        require(len(meshes) == 1, f'{name}: expected one imported mesh, got {task.imported_object_paths}')
        mesh = meshes[0]
    settings = mesh_editor.get_lod_build_settings(mesh, 0)
    settings.set_editor_property('recompute_normals', False)
    settings.set_editor_property('recompute_tangents', True)
    settings.set_editor_property('use_mikk_t_space', True)
    mesh_editor.set_lod_build_settings(mesh, 0, settings)
    if mesh.get_editor_property('nanite_settings').enabled:
        nanite = mesh.get_editor_property('nanite_settings').copy()
        nanite.enabled = False
        mesh_editor.set_nanite_settings(mesh, nanite, True)
    if mesh_editor.get_simple_collision_count(mesh) != 0:
        mesh_editor.remove_collisions(mesh)
    verify_mesh(mesh, name, record, mesh_editor)
    mesh.set_material(0, material)
    require(mesh.get_material(0) == material, f'{name}: material assignment failed')
    if not already_imported:
        if old_mesh:
            require(ASSETS.delete_asset(path), f'{name}: could not replace owned mesh')
        require(ASSETS.rename_asset(mesh.get_path_name(), path), f'{name}: could not publish mesh as {path}')
    ASSETS.set_metadata_tag(mesh, 'AshThresholdCraftSHA256', record['sha256'])
    save(mesh)
    ue.log(f'ASH_THRESHOLD_CRAFT_ASSET {name} triangles={record["triangles"]} sections=1')


IRON_RECIPES = (
    ('MI_AW_Craft_GatehouseIron', 'Gatehouse_Iron', .83, .31, .73),
    ('MI_AW_Craft_ChapelStrap', 'Chapel_StrapIron', .89, .34, .64),
    ('MI_AW_Craft_ChapelHandle', 'Chapel_HandleIron', .60, .25, .76),
)
MESH_MATERIALS = (
    ('SM_AW_Craft_ChapelArris', 'M_AW_Craft_ChapelStone'),
    ('SM_AW_Craft_GatehouseOak', 'M_AW_Craft_GatehouseOak'),
    ('SM_AW_Craft_GatehousePins', 'MI_AW_Craft_GatehouseIron'),
)

def main(verify_only=False):
    records = json.loads((WORK / 'mesh_manifest.json').read_text())
    stone, oak = scan(STONE), scan(OAK)
    originals = [load(IRON_SOURCE + recipe[1], ue.MaterialInstanceConstant) for recipe in IRON_RECIPES]
    mesh_editor = (ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
                   or ue.get_default_object(ue.StaticMeshEditorSubsystem))
    require(mesh_editor, 'StaticMeshEditorSubsystem unavailable')
    if verify_only:
        for name, material_name in MESH_MATERIALS:
            mesh = load(GEOMETRY + '/' + name, ue.StaticMesh)
            record = records[name]
            verify_mesh(mesh, name, record, mesh_editor)
            require(ASSETS.get_metadata_tag(mesh, 'AshThresholdCraftSHA256') == record['sha256'], f'{name}: source digest mismatch')
            require(mesh.get_material(0) == load(MATERIALS + '/' + material_name, ue.MaterialInterface), f'{name}: material mismatch')
            ue.log(f'ASH_THRESHOLD_CRAFT_RELOADED {name} triangles={record["triangles"]} material={material_name}')
        for _, name in MESH_MATERIALS[:2]:
            material = load(MATERIALS + '/' + name, ue.Material)
            for pin in ('BASE_COLOR', 'NORMAL', 'ROUGHNESS', 'AMBIENT_OCCLUSION', 'SPECULAR'):
                prop = getattr(ue.MaterialProperty, 'MP_' + pin)
                require(EDIT.get_material_property_input_node(material, prop), f'{name}: disconnected {pin}')
        for name, _, roughness, normal, metalness in IRON_RECIPES:
            material = load(MATERIALS + '/' + name, ue.MaterialInstanceConstant)
            for key, target in zip(('RoughnessFactor', 'NormalScale', 'MetallicFactor'), (roughness, normal, metalness)):
                actual = EDIT.get_material_instance_scalar_parameter_value(material, key)
                require(abs(actual - target) < 1e-4, f'{name}: {key} read back as {actual}, expected {target}')
        ue.log('ASH_THRESHOLD_CRAFT_RELOAD_OK meshes=3 stone_oak_materials=2 iron_instances=3')
        return
    materials = {}
    for _, name in MESH_MATERIALS[:2]:
        if name == 'M_AW_Craft_ChapelStone':
            materials[name] = make_scan_material(name, stone, (.78, .79, .77), .62, .64, .31, .30)
        else:
            materials[name] = make_scan_material(name, oak, (.91, .83, .72), .72, .62, .32, .23)
    for (name, _, *values), source in zip(IRON_RECIPES, originals):
        materials[name] = make_iron(name, source, *values)
    for name, material_name in MESH_MATERIALS:
        import_mesh(name, records[name], materials[material_name], mesh_editor)
    staging = '/Game/__ThresholdCraftImport'
    if ASSETS.does_directory_exist(staging):
        require(ASSETS.delete_directory(staging), 'Could not clean ThresholdCraft import staging')
    ue.log('ASH_THRESHOLD_CRAFT_IMPORT_OK meshes=3 stone_oak_materials=2 iron_instances=3')


if __name__ == '__main__':
    main(verify_only='-AshVerifyThresholdCraft' in ue.SystemLibrary.get_command_line().split())
