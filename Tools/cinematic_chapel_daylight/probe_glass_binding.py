"""Read-only UE inspection. Inherited source blend and texture bindings are not implied by glTF alphaMode."""
import unreal as u
m=u.load_asset('/Game/ThreeOriginal/landmarks/landmarks/Materials/landmarks_2');assert m
while m:
 print('ASH_GLASS_PARENT',m.get_path_name(),m.get_class().get_name(),flush=True)
 if isinstance(m,u.MaterialInstanceConstant):
  o=m.get_editor_property('base_property_overrides');print('ASH_GLASS_OVERRIDE',o.export_text(),flush=True)
  for n in u.MaterialEditingLibrary.get_texture_parameter_names(m):
   t=u.MaterialEditingLibrary.get_material_instance_texture_parameter_value(m,n); print('ASH_GLASS_TEXTURE',str(n),t.get_path_name() if t else None,flush=True)
  m=m.get_editor_property('parent')
 else: print('ASH_GLASS_MASTER',m.get_editor_property('blend_mode'),m.get_editor_property('shading_model'),flush=True);break
