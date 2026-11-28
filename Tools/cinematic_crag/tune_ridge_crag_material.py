"""Crag-only wet-stone color/roughness pass. No Build/Cook, no other assets."""
import json
import unreal as u

MODEL = '/Game/ThreePlayable/CinematicDressing/Source/RidgeCrag/RidgeCrag/Materials/model.model'
BASE_TEX = '/Game/ThreePlayable/CinematicDressing/Source/RidgeCrag/RidgeCrag/Textures/texture_diffuse.texture_diffuse'
NORMAL_TEX = '/Game/ThreePlayable/CinematicDressing/Source/RidgeCrag/RidgeCrag/Textures/texture_normal.texture_normal'
MR_TEX = '/Game/ThreePlayable/CinematicDressing/Source/RidgeCrag/RidgeCrag/Textures/texture_metallic-texture_roughness.texture_metallic-texture_roughness'
OUT = '/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Tools/cinematic_crag/generated/material-color-report.json'


def require(ok, msg):
    if not ok:
        raise RuntimeError(msg)


def scalar(mat, name):
    return u.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(mat, name)


def vector(mat, name):
    return u.MaterialEditingLibrary.get_material_instance_vector_parameter_value(mat, name)


def tex(mat, name):
    return u.MaterialEditingLibrary.get_material_instance_texture_parameter_value(mat, name)


mat = u.load_asset(MODEL)
require(mat is not None, 'missing crag material')
before = {
    'BaseColorFactor': vector(mat, 'BaseColorFactor'),
    'MetallicFactor': scalar(mat, 'MetallicFactor'),
    'RoughnessFactor': scalar(mat, 'RoughnessFactor'),
    'SpecularFactor': scalar(mat, 'SpecularFactor'),
    'NormalScale': scalar(mat, 'NormalScale'),
}

# Multiplicative only: authored albedo/normal/MR stay intact, so moss and
# cracks survive.  Slight cool-green bias keeps the rock in the mossy terrain
# family rather than a neutral dark-grey block.
new_color = u.LinearColor(0.66, 0.70, 0.68, 1.0)
new_metallic = 0.0
new_roughness = 0.82
new_specular = 0.42
new_normal = 1.10

require(tex(mat, 'BaseColorTexture') and tex(mat, 'BaseColorTexture').get_path_name() == BASE_TEX, 'base texture missing or wrong')
require(tex(mat, 'NormalTexture') and tex(mat, 'NormalTexture').get_path_name() == NORMAL_TEX, 'normal texture missing or wrong')
require(tex(mat, 'MetallicRoughnessTexture') and tex(mat, 'MetallicRoughnessTexture').get_path_name() == MR_TEX, 'MR texture missing or wrong')

u.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mat, 'BaseColorFactor', new_color)
u.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mat, 'MetallicFactor', new_metallic)
u.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mat, 'RoughnessFactor', new_roughness)
u.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mat, 'SpecularFactor', new_specular)
u.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mat, 'NormalScale', new_normal)
require(u.EditorAssetLibrary.save_loaded_asset(mat, False), 'save failed')

after = {
    'BaseColorFactor': vector(mat, 'BaseColorFactor'),
    'MetallicFactor': scalar(mat, 'MetallicFactor'),
    'RoughnessFactor': scalar(mat, 'RoughnessFactor'),
    'SpecularFactor': scalar(mat, 'SpecularFactor'),
    'NormalScale': scalar(mat, 'NormalScale'),
    'BaseColorTexture': tex(mat, 'BaseColorTexture').get_path_name(),
    'NormalTexture': tex(mat, 'NormalTexture').get_path_name(),
    'MetallicRoughnessTexture': tex(mat, 'MetallicRoughnessTexture').get_path_name(),
}
require(abs(after['MetallicFactor'] - new_metallic) < 1e-6, 'metallic did not persist')
require(abs(after['RoughnessFactor'] - new_roughness) < 1e-6, 'roughness did not persist')
require(abs(after['SpecularFactor'] - new_specular) < 1e-6, 'specular did not persist')
require(abs(after['NormalScale'] - new_normal) < 1e-6, 'normal scale did not persist')
report = {'material': mat.get_path_name(), 'before': {k: str(v) for k, v in before.items()}, 'after': {k: str(v) for k, v in after.items()}, 'policy': 'multiplicative crag-only wet stone; authored textures retained'}
with open(OUT, 'w') as f:
    json.dump(report, f, indent=2); f.write('\n')
print('RIDGE_CRAG_COLOR_TUNE_OK ' + json.dumps(report))
