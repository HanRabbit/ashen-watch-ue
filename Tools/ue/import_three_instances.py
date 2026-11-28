"""Build courtyard ISMs from the runtime snapshot. AW_SCATTER_VERIFY=1 is read-only."""
import json
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parent))
from three_ism import component, fill, verify

MAP = '/Game/Maps/ThreeOriginal'
ROOT = '/Game/ThreeOriginal/Scatter'
PREFIX = 'Three_Scatter_'
SOURCE = Path(ue.Paths.project_dir()).resolve() / 'SourceArt/three/instances'
asset = ue.EditorAssetLibrary
level = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
mel = ue.MaterialEditingLibrary
spec = json.loads((SOURCE / 'instances.json').read_text())
verify_only = os.environ.get('AW_SCATTER_VERIFY') == '1'


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def prototypes():
    folder = ROOT + '/CourtyardScatter/StaticMeshes'
    if not verify_only and not asset.does_directory_exist(folder):
        task = ue.AssetImportTask()
        task.filename = str(SOURCE / 'CourtyardScatter.glb')
        task.destination_path, task.automated, task.save = ROOT, True, True
        ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    result = {}
    for g in spec['groups']:
        mesh = ue.load_asset(f'{folder}/SM_{g["key"]}')
        require(isinstance(mesh, ue.StaticMesh), f'Missing prototype {g["key"]}')
        settings = mesh.get_editor_property('nanite_settings').copy()
        if settings.enabled and not verify_only:
            settings.enabled = False
            mesh.set_editor_property('nanite_settings', settings)
            require(asset.save_loaded_asset(mesh, False), 'Cannot save prototype')
        require(mesh.get_num_triangles(0) == g['triangles'], f'LOD0 differs for {mesh.get_name()}')
        bounds = mesh.get_bounding_box()
        for src, actual in zip(g['localBox'], (bounds.min, bounds.max)):
            require(max(abs(100 * src[i] - a) for i, a in zip((0, 2, 1), (actual.x, actual.y, actual.z))) < .1,
                    f'Prototype pivot/size differs: {mesh.get_name()}')
        result[g['key']] = mesh
    return result


def scatter_material(kind, params):
    name = 'M_Scatter_' + kind
    mat = ue.load_asset(f'{ROOT}/{name}') if asset.does_asset_exist(f'{ROOT}/{name}') else None
    if mat and (verify_only or os.environ.get('AW_SCATTER_REBUILD_MATERIALS') != '1'):
        return mat
    require(not verify_only, 'Missing tint material: ' + kind)
    src = ue.load_asset(f'{ROOT}/CourtyardScatter/Materials/Src_{kind}')
    textures = {str(v.parameter_info.name): v.parameter_value for v in src.texture_parameter_values}
    if mat:
        mel.delete_all_material_expressions(mat)
    else:
        mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, ROOT, ue.Material, ue.MaterialFactoryNew())
    mat.set_editor_property('two_sided', params['twoSided'])
    mat.set_editor_property('blend_mode', ue.BlendMode.BLEND_MASKED)
    mat.set_editor_property('opacity_mask_clip_value', params['clip'])
    mat.set_editor_property('used_with_instanced_static_meshes', True)

    def node(cls, x, y, **kw):
        e = mel.create_material_expression(mat, cls, x, y)
        for k, v in kw.items():
            e.set_editor_property(k, v)
        return e

    def link(a, output, b, pin):
        require(mel.connect_material_expressions(a, output, b, pin), f'Cannot connect {pin}')

    def to(a, output, prop):
        require(mel.connect_material_property(a, output, prop), f'Cannot connect {prop}')

    def sample(param, y, sampler):
        return node(ue.MaterialExpressionTextureSample, -850, y, texture=textures[param], sampler_type=sampler)

    prop, sampler = ue.MaterialProperty, ue.MaterialSamplerType
    albedo = sample('BaseColorTexture', 0, sampler.SAMPLERTYPE_COLOR)
    tint = node(ue.MaterialExpressionConstant3Vector, -850, 300, constant=ue.LinearColor(*params['base'], 1))
    base = node(ue.MaterialExpressionMultiply, -550, 70)
    link(albedo, 'RGB', base, 'A'); link(tint, '', base, 'B')
    rgb = node(ue.MaterialExpressionPerInstanceCustomData3Vector, -550, 280,
               data_index=0, const_default_value=ue.LinearColor(1, 1, 1, 1))
    final = node(ue.MaterialExpressionMultiply, -250, 160)
    # The non-Nanite ISM vertex factory exposes custom data in the vertex stage.
    varying = node(ue.MaterialExpressionVertexInterpolator, -360, 300)
    link(rgb, '', varying, ''); link(base, '', final, 'A'); link(varying, '', final, 'B')
    to(final, '', prop.MP_BASE_COLOR); to(albedo, 'A', prop.MP_OPACITY_MASK)
    rough = node(ue.MaterialExpressionConstant, -600, 540, r=params['roughness'])
    if params['roughnessMap']:
        arm = sample('MetallicRoughnessTexture', 650, sampler.SAMPLERTYPE_LINEAR_COLOR)
        product = node(ue.MaterialExpressionMultiply, -300, 560)
        link(arm, 'G', product, 'A'); link(rough, '', product, 'B'); rough = product
    to(rough, '', prop.MP_ROUGHNESS)
    if params['normal']:
        to(sample('NormalTexture', 900, sampler.SAMPLERTYPE_NORMAL), 'RGB', prop.MP_NORMAL)
    mel.recompile_material(mat)
    require(asset.save_loaded_asset(mat, False), 'Cannot save ' + name)
    return mat




require(spec['version'] == 1 and sum(len(g['instances']) for g in spec['groups']) == 2139, 'Incomplete snapshot')
meshes = prototypes()
mats = {k: scatter_material(k,p) for k,p in spec['materials'].items()}
require(level.load_level(MAP), 'Cannot open ThreeOriginal')
seen = actors.get_all_level_actors()
for group in spec['groups']:
    key = group['key']; label = PREFIX + key
    comp = component(label, [a for a in seen if a.get_actor_label() == label], verify_only)
    mesh, mat = meshes[key], mats[group['kind']]
    if not verify_only:
        fill(comp, group, mesh, mat)
    verify(comp, group, mesh, mat)
require(sum(a.get_actor_label().startswith(PREFIX) for a in actors.get_all_level_actors()) == len(meshes), 'Unexpected scatter actors')
if not verify_only:
    require(level.save_current_level(), 'Cannot save map')
ue.log('SCATTER_OK ' + ('readback' if verify_only else 'saved'))
