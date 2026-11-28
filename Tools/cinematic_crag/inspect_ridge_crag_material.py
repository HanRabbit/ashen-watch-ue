"""Read-only UE inspection for RidgeCrag material usage flags and texture binds."""
import json
import unreal as u

ASSET = '/Game/ThreePlayable/CinematicDressing/SM_RidgeCrag'
MAT = '/Game/ThreePlayable/CinematicDressing/Source/RidgeCrag/RidgeCrag/Materials/model.model'
TEX_BASE = '/Game/ThreePlayable/CinematicDressing/Source/RidgeCrag/RidgeCrag/Textures/texture_diffuse.texture_diffuse'
TEX_N = '/Game/ThreePlayable/CinematicDressing/Source/RidgeCrag/RidgeCrag/Textures/texture_normal.texture_normal'
TEX_MR = '/Game/ThreePlayable/CinematicDressing/Source/RidgeCrag/RidgeCrag/Textures/texture_metallic-texture_roughness.texture_metallic-texture_roughness'


def describe(label, obj):
    print('---', label, obj)
    if not obj:
        return
    print('class', obj.get_class().get_name(), 'path', obj.get_path_name())
    for p in ('used_with_instanced_static_meshes', 'used_with_nanite', 'used_with_static_lighting', 'used_with_ skeletal_mesh'):
        try:
            print(p, obj.get_editor_property(p))
        except Exception as e:
            print(p, 'ERR', type(e).__name__, str(e)[:160])
    try:
        print('parent', obj.get_editor_property('parent'))
    except Exception as e:
        print('parent ERR', type(e).__name__, str(e)[:160])
    try:
        print('nanite_settings', obj.get_editor_property('nanite_settings'))
    except Exception as e:
        print('nanite_settings ERR', type(e).__name__, str(e)[:160])


mesh = u.load_asset(ASSET)
describe('mesh', mesh)
print('nanite enabled', mesh.get_editor_property('nanite_settings').enabled if mesh else None)
print('triangles', mesh.get_num_triangles(0) if mesh else None)
for i, sm in enumerate(mesh.static_materials if mesh else []):
    print('slot', i, 'material_interface', sm.material_interface, 'material_slot_name', sm.material_slot_name)
    describe('slot material', sm.material_interface)
    p = sm.material_interface.get_editor_property('parent') if sm.material_interface else None
    describe('slot parent', p)
    if p:
        try:
            gp = p.get_editor_property('parent')
            describe('slot grandparent', gp)
        except Exception as e:
            print('grandparent ERR', e)

for label, path in [('instance', MAT), ('base', TEX_BASE), ('normal', TEX_N), ('mr', TEX_MR)]:
    obj = u.load_asset(path)
    print('===', label, path, obj)
    if obj is None:
        continue
    print('class', obj.get_class().get_name(), 'path', obj.get_path_name())
    if label != 'instance':
        try:
            print('size', obj.blueprint_get_size_x(), obj.blueprint_get_size_y(), 'srgb', obj.srgb)
        except Exception as e:
            print('texture info ERR', e)

inst = u.load_asset(MAT)
if inst:
    for param in ('BaseColorTexture', 'NormalTexture', 'MetallicRoughnessTexture'):
        try:
            print('param', param, '=', u.MaterialEditingLibrary.get_material_instance_texture_parameter_value(inst, param))
        except Exception as e:
            print('param', param, 'ERR', type(e).__name__, str(e)[:200])
    print('scalar params', [str(x) for x in u.MaterialEditingLibrary.get_scalar_parameter_names(inst)])
    print('vector params', [str(x) for x in u.MaterialEditingLibrary.get_vector_parameter_names(inst)])
    print('texture params', [str(x) for x in u.MaterialEditingLibrary.get_texture_parameter_names(inst)])
