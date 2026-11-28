import unreal as u
m=u.load_asset('/Game/ThreePlayable/Scene/Nanite/SM_AW_Scene_Landmarks_OpaqueNanite');print('ASH_CARD_MESH',m,flush=True)
print('ASH_CARD_API',[(k,str(getattr(m,k))[:40]) for k in dir(m) if ('source' in k or 'lod_build' in k)],flush=True)
for k in ['source_models','lod_group']:
 try:
  a=m.get_editor_property(k);print('ASH_CARD_PROP',k,str(a)[:170],flush=True)
 except Exception as e:print('ASH_CARD_PROP',k,str(e)[:170],flush=True)
for k in ['StaticMeshEditorSubsystem','EditorStaticMeshLibrary']:
 try:
  c=getattr(u,k);sub=u.get_editor_subsystem(c) if k.endswith('Subsystem') else c;print('ASH_CARD_SUB',k,sub,flush=True);print('ASH_CARD_CONF',sub.get_lod_build_settings(m,0).get_editor_property('max_lumen_mesh_cards'),flush=True)
 except Exception as e:print('ASH_CARD_ERR',str(e)[:150],flush=True)
