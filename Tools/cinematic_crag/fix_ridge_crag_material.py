"""Crag-only material usage-flag fix and persistence.

Creates a private crag parent-material chain so the shared Interchange default
material is not modified.  No Build/Cook, no map edit, no other asset edit.
"""
import json
import unreal as u

ROOT = '/Game/ThreePlayable/CinematicDressing'
MESH = ROOT + '/SM_RidgeCrag.SM_RidgeCrag'
MODEL = ROOT + '/Source/RidgeCrag/RidgeCrag/Materials/model.model'
SRC_BASE = '/InterchangeAssets/gltf/M_Default.M_Default'
SRC_MI = '/InterchangeAssets/gltf/MaterialInstances/MI_Default_Opaque_DS.MI_Default_Opaque_DS'
NEW_BASE = ROOT + '/Source/RidgeCrag/RidgeCrag/Materials/M_RidgeCrag_Default'
NEW_MI = ROOT + '/Source/RidgeCrag/RidgeCrag/Materials/MI_RidgeCrag_Default'
TEX_BASE = ROOT + '/Source/RidgeCrag/RidgeCrag/Textures/texture_diffuse.texture_diffuse'
TEX_N = ROOT + '/Source/RidgeCrag/RidgeCrag/Textures/texture_normal.texture_normal'
TEX_MR = ROOT + '/Source/RidgeCrag/RidgeCrag/Textures/texture_metallic-texture_roughness.texture_metallic-texture_roughness'
REPORT = '/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Tools/cinematic_crag/generated/material-fix-report.json'


def require(ok, msg):
    if not ok:
        raise RuntimeError(msg)


def load(path):
    obj = u.load_asset(path)
    require(obj is not None, 'missing asset ' + path)
    return obj


def duplicate_or_load(src, dst):
    if u.EditorAssetLibrary.does_asset_exist(dst):
        return load(dst)
    obj = u.EditorAssetLibrary.duplicate_asset(src, dst)
    require(obj is not None, 'duplicate failed ' + src + ' -> ' + dst)
    return obj


def tex(obj, param):
    return u.MaterialEditingLibrary.get_material_instance_texture_parameter_value(obj, param)


mesh = load(MESH)
model = load(MODEL)
src_base = load(SRC_BASE)
src_mi = load(SRC_MI)
require(mesh.get_editor_property('nanite_settings').enabled, 'mesh Nanite is not enabled')
require(mesh.get_num_triangles(0) == 340000, 'unexpected crag LOD0 triangle count')
require(len(mesh.static_materials) == 1, 'unexpected crag draw slots')
require(mesh.static_materials[0].material_interface.get_path_name() == model.get_path_name(), 'draw slot is not model.model')

# Build a crag-private parent chain.  The shared /InterchangeAssets default is
# intentionally left untouched.
new_base = duplicate_or_load(SRC_BASE, NEW_BASE)
new_mi = duplicate_or_load(SRC_MI, NEW_MI)
require(new_base.get_class().get_name() == 'Material', 'new parent is not a Material')
require(new_mi.get_class().get_name() == 'MaterialInstanceConstant', 'new parent is not a MIC')

new_base.set_editor_property('used_with_instanced_static_meshes', True)
new_base.set_editor_property('used_with_nanite', True)
new_mi.set_editor_property('parent', new_base)
model.set_editor_property('parent', new_mi)

# Reassert Nanite on the crag mesh only.
settings = mesh.get_editor_property('nanite_settings').copy()
settings.enabled = True
settings.keep_percent_triangles = 1.0
settings.fallback_target = u.NaniteFallbackTarget.PERCENT_TRIANGLES
settings.fallback_percent_triangles = 1.0
settings.fallback_relative_error = 0.0
settings.explicit_tangents = True
mesh.set_editor_property('nanite_settings', settings)

assets = [new_base, new_mi, model, mesh]
for obj in assets:
    require(u.EditorAssetLibrary.save_loaded_asset(obj, False), 'save failed: ' + obj.get_path_name())

# Readback after save.
base_flags = {
    'used_with_instanced_static_meshes': bool(new_base.get_editor_property('used_with_instanced_static_meshes')),
    'used_with_nanite': bool(new_base.get_editor_property('used_with_nanite')),
}
model_parent = model.get_editor_property('parent').get_path_name()
mi_parent = new_mi.get_editor_property('parent').get_path_name()
base_tex = tex(model, 'BaseColorTexture')
normal_tex = tex(model, 'NormalTexture')
mr_tex = tex(model, 'MetallicRoughnessTexture')
require(base_flags['used_with_instanced_static_meshes'], 'ISM usage flag did not persist')
require(base_flags['used_with_nanite'], 'Nanite usage flag did not persist')
require(model_parent == new_mi.get_path_name(), 'model parent did not persist')
require(mi_parent == new_base.get_path_name(), 'MI parent did not persist')
require(base_tex and base_tex.get_path_name() == TEX_BASE, 'BaseColorTexture is not the authored crag texture')
require(normal_tex and normal_tex.get_path_name() == TEX_N, 'NormalTexture is not the authored crag texture')
require(mr_tex and mr_tex.get_path_name() == TEX_MR, 'MetallicRoughnessTexture is not the authored crag texture')
require(mesh.get_editor_property('nanite_settings').enabled, 'mesh Nanite did not persist')

report = {
    'mesh': mesh.get_path_name(),
    'draw_slot_material': model.get_path_name(),
    'draw_slot_parent': model_parent,
    'parent_material': new_base.get_path_name(),
    'parent_flags': base_flags,
    'parent_material_instance': new_mi.get_path_name(),
    'parent_material_instance_parent': mi_parent,
    'nanite': bool(mesh.get_editor_property('nanite_settings').enabled),
    'lod0_triangles': int(mesh.get_num_triangles(0)),
    'base_color_texture': base_tex.get_path_name(),
    'normal_texture': normal_tex.get_path_name(),
    'metallic_roughness_texture': mr_tex.get_path_name(),
    'shared_interchange_default_untouched': src_base.get_path_name(),
    'saved': [obj.get_path_name() for obj in assets],
}
with open(REPORT, 'w') as f:
    json.dump(report, f, indent=2)
    f.write('\n')
print('RIDGE_CRAG_MATERIAL_FIX_OK ' + json.dumps(report))
