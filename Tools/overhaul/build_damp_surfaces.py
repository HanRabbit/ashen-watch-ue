"""Splice dew/puddle response into the scene surface masters through MPC_AW_Weather.

Leaves every existing node and Material Instance intact: BaseColor, Roughness and
Normal are re-routed through a small damp stage keyed by the director's 'Damp'
scalar. Rerunning only refreshes the HLSL. Never opens or saves a level.
  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript -script=Tools/overhaul/build_damp_surfaces.py -unattended -NullRHI
"""
from pathlib import Path
import unreal as u
A, L = u.EditorAssetLibrary, u.MaterialEditingLibrary
MPC = '/Game/ThreePlayable/Atmosphere/MPC_AW_Weather'
MASTERS = ['/Game/ThreePlayable/Scene/Materials/M_AW_SceneSurface_AO',
           '/Game/ThreePlayable/Scene/Materials/M_AW_SceneSurface_NoAO',
           '/Game/ThreePlayable/Scene/Materials/M_AW_ChapelThreshold_AO']
TAG = 'AW_DampMask'
code = Path(__file__).with_name('damp_mask.hlsl').read_text()

if A.does_asset_exist(MPC):
    mpc = u.load_asset(MPC)
else:
    mpc = u.AssetToolsHelpers.get_asset_tools().create_asset('MPC_AW_Weather', '/Game/ThreePlayable/Atmosphere',
                                                           u.MaterialParameterCollection, u.MaterialParameterCollectionFactoryNew())
params = list(mpc.get_editor_property('scalar_parameters'))
if not any(str(p.get_editor_property('parameter_name')) == 'Damp' for p in params):
    p = u.CollectionScalarParameter(); p.set_editor_property('parameter_name', 'Damp'); p.set_editor_property('default_value', 0.0)
    params.append(p); mpc.set_editor_property('scalar_parameters', params)
assert A.save_loaded_asset(mpc, False)

def output_name(m, prop):
    try: return L.get_material_property_input_node_output_name(m, prop)
    except Exception: return ''

for path in MASTERS:
    if not A.does_asset_exist(path):
        u.log_warning(f'ASH_DAMP missing {path}'); continue
    m = u.load_asset(path); m.modify()
    existing = [e for e in L.get_material_expressions(m) if isinstance(e, u.MaterialExpressionCustom) and e.get_editor_property('desc') == TAG]
    if existing:
        existing[0].modify(); existing[0].set_editor_property('code', code)
        assert not L.recompile_material(m); assert A.save_loaded_asset(m, False)
        u.log(f'ASH_DAMP refreshed {path}'); continue
    src = {}
    for prop in (u.MaterialProperty.MP_BASE_COLOR, u.MaterialProperty.MP_ROUGHNESS, u.MaterialProperty.MP_NORMAL):
        node = L.get_material_property_input_node(m, prop)
        assert node is not None, f'{path}: {prop} unconnected'
        src[prop] = (node, output_name(m, prop))
    X, Y = 2600, 0
    def n(cls, dx, dy): return L.create_material_expression(m, cls, X + dx, Y + dy)
    world = n(u.MaterialExpressionWorldPosition, 0, -400)
    normal = n(u.MaterialExpressionVertexNormalWS, 0, -300)
    coll = n(u.MaterialExpressionCollectionParameter, 0, -200)
    coll.set_editor_property('collection', mpc); coll.set_editor_property('parameter_name', 'Damp')
    mask = n(u.MaterialExpressionCustom, 250, -300)
    mask.set_editor_property('desc', TAG); mask.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT2)
    mask.set_editor_property('code', code)
    pins = []
    for k in ('W', 'N', 'Damp'):
        p = u.CustomInput(); p.set_editor_property('input_name', k); pins.append(p)
    mask.set_editor_property('inputs', pins)
    assert L.connect_material_expressions(world, '', mask, 'W')
    assert L.connect_material_expressions(normal, '', mask, 'N')
    assert L.connect_material_expressions(coll, '', mask, 'Damp')
    dmp = n(u.MaterialExpressionComponentMask, 500, -340); dmp.set_editor_property('r', True); dmp.set_editor_property('g', False)
    pud = n(u.MaterialExpressionComponentMask, 500, -260); pud.set_editor_property('r', False); pud.set_editor_property('g', True)
    assert L.connect_material_expressions(mask, '', dmp, '') and L.connect_material_expressions(mask, '', pud, '')
    # Base colour: wet porous stone darkens ~35%; standing water a little more.
    bnode, bout = src[u.MaterialProperty.MP_BASE_COLOR]
    darken = n(u.MaterialExpressionCustom, 750, -420); darken.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT3)
    darken.set_editor_property('code', 'return C * (1.0 - 0.36 * D) * (1.0 - 0.14 * P);')
    pins = []
    for k in ('C', 'D', 'P'):
        p = u.CustomInput(); p.set_editor_property('input_name', k); pins.append(p)
    darken.set_editor_property('inputs', pins)
    assert L.connect_material_expressions(bnode, bout, darken, 'C')
    assert L.connect_material_expressions(dmp, '', darken, 'D') and L.connect_material_expressions(pud, '', darken, 'P')
    assert L.connect_material_property(darken, '', u.MaterialProperty.MP_BASE_COLOR)
    # Roughness: damp film halves it; puddles become a near-mirror for Lumen reflections.
    rnode, rout = src[u.MaterialProperty.MP_ROUGHNESS]
    rough = n(u.MaterialExpressionCustom, 750, -300); rough.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT1)
    rough.set_editor_property('code', 'return lerp(lerp(R, R * 0.48, D), 0.05, P);')
    pins = []
    for k in ('R', 'D', 'P'):
        p = u.CustomInput(); p.set_editor_property('input_name', k); pins.append(p)
    rough.set_editor_property('inputs', pins)
    assert L.connect_material_expressions(rnode, rout, rough, 'R')
    assert L.connect_material_expressions(dmp, '', rough, 'D') and L.connect_material_expressions(pud, '', rough, 'P')
    assert L.connect_material_property(rough, '', u.MaterialProperty.MP_ROUGHNESS)
    # Normal: water fills the joints, so puddles flatten the tangent-space normal.
    nnode, nout = src[u.MaterialProperty.MP_NORMAL]
    flat = n(u.MaterialExpressionCustom, 750, -180); flat.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT3)
    flat.set_editor_property('code', 'return normalize(lerp(Nt, float3(0, 0, 1), 0.85 * P));')
    pins = []
    for k in ('Nt', 'P'):
        p = u.CustomInput(); p.set_editor_property('input_name', k); pins.append(p)
    flat.set_editor_property('inputs', pins)
    assert L.connect_material_expressions(nnode, nout, flat, 'Nt')
    assert L.connect_material_expressions(pud, '', flat, 'P')
    assert L.connect_material_property(flat, '', u.MaterialProperty.MP_NORMAL)
    errs = L.recompile_material(m); assert not errs, (path, errs)
    assert A.save_loaded_asset(m, False)
    u.log(f'ASH_DAMP spliced {path} base={bout or "-"} rough={rout or "-"} normal={nout or "-"}')
u.log('ASH_DAMP_OK')
