import unreal as u
P='/Game/ThreePlayable/CinematicDressing/Source/RidgeCrag/RidgeCrag/Materials/model.model'
m=u.load_asset(P)
for name in ('BaseColorFactor','MetallicFactor','RoughnessFactor','NormalScale','OcclusionStrength','SpecularFactor','MetallicRoughnessTexture_OffsetScale','BaseColorTexture_OffsetScale'):
    try:
        if name in ('BaseColorFactor','MetallicRoughnessTexture_OffsetScale','BaseColorTexture_OffsetScale'):
            print(name, m.get_editor_property(name))
        else:
            print(name, u.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(m,name))
    except Exception as e:
        try: print(name, u.MaterialEditingLibrary.get_material_instance_vector_parameter_value(m,name))
        except Exception as e2: print(name,'ERR',e,e2)
