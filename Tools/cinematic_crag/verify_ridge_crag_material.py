"""Read-only post-restart verification of the RidgeCrag material fix."""
import json
import unreal as u

ROOT = '/Game/ThreePlayable/CinematicDressing'
MESH = ROOT + '/SM_RidgeCrag.SM_RidgeCrag'
MODEL = ROOT + '/Source/RidgeCrag/RidgeCrag/Materials/model.model'
BASE = ROOT + '/Source/RidgeCrag/RidgeCrag/Materials/M_RidgeCrag_Default.M_RidgeCrag_Default'
MI = ROOT + '/Source/RidgeCrag/RidgeCrag/Materials/MI_RidgeCrag_Default.MI_RidgeCrag_Default'
TEX = {
    'BaseColorTexture': ROOT + '/Source/RidgeCrag/RidgeCrag/Textures/texture_diffuse.texture_diffuse',
    'NormalTexture': ROOT + '/Source/RidgeCrag/RidgeCrag/Textures/texture_normal.texture_normal',
    'MetallicRoughnessTexture': ROOT + '/Source/RidgeCrag/RidgeCrag/Textures/texture_metallic-texture_roughness.texture_metallic-texture_roughness',
}
OUT = '/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Tools/cinematic_crag/generated/material-verify-after-restart.json'

mesh = u.load_asset(MESH)
model = u.load_asset(MODEL)
base = u.load_asset(BASE)
mi = u.load_asset(MI)
assert mesh and model and base and mi
assert mesh.get_editor_property('nanite_settings').enabled
assert mesh.get_num_triangles(0) == 340000
assert len(mesh.static_materials) == 1
assert mesh.static_materials[0].material_interface.get_path_name() == model.get_path_name()
assert bool(base.get_editor_property('used_with_instanced_static_meshes'))
assert bool(base.get_editor_property('used_with_nanite'))
assert model.get_editor_property('parent').get_path_name() == mi.get_path_name()
assert mi.get_editor_property('parent').get_path_name() == base.get_path_name()
textures = {}
for param, expected in TEX.items():
    tex = u.MaterialEditingLibrary.get_material_instance_texture_parameter_value(model, param)
    assert tex and tex.get_path_name() == expected
    textures[param] = tex.get_path_name()
color = {
    'BaseColorFactor': str(u.MaterialEditingLibrary.get_material_instance_vector_parameter_value(model, 'BaseColorFactor')),
    'MetallicFactor': float(u.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(model, 'MetallicFactor')),
    'RoughnessFactor': float(u.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(model, 'RoughnessFactor')),
    'SpecularFactor': float(u.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(model, 'SpecularFactor')),
    'NormalScale': float(u.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(model, 'NormalScale')),
}
assert abs(color['MetallicFactor']) < 1e-6
assert abs(color['RoughnessFactor'] - 0.82) < 1e-4
assert abs(color['SpecularFactor'] - 0.42) < 1e-4
assert abs(color['NormalScale'] - 1.10) < 1e-4
report = {
    'color_after_restart': color,
    'mesh': mesh.get_path_name(),
    'draw_slot': mesh.static_materials[0].material_interface.get_path_name(),
    'draw_slot_parent': model.get_editor_property('parent').get_path_name(),
    'parent_material': base.get_path_name(),
    'parent_flags': {
        'used_with_instanced_static_meshes': bool(base.get_editor_property('used_with_instanced_static_meshes')),
        'used_with_nanite': bool(base.get_editor_property('used_with_nanite')),
    },
    'nanite': bool(mesh.get_editor_property('nanite_settings').enabled),
    'lod0_triangles': int(mesh.get_num_triangles(0)),
    'textures': textures,
    'post_restart': True,
}
with open(OUT, 'w') as f:
    json.dump(report, f, indent=2); f.write('\n')
print('RIDGE_CRAG_MATERIAL_VERIFY_OK ' + json.dumps(report))
