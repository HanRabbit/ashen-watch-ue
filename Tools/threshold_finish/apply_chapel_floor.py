"""Apply just the chapel entry finish. Run as a UE Python commandlet with -NullRHI."""
from pathlib import Path
import unreal as ue

A = ue.EditorAssetLibrary
L = ue.MaterialEditingLibrary
ROOT = '/Game/ThreePlayable/Scene/Materials/'
BASE = ROOT + 'M_AW_SceneSurface_AO'
FINISH = ROOT + 'M_AW_ChapelThreshold_AO'
# Original addChapelApproach() scales; 0 keeps the previous sill finish.
RECEIVERS = {'MI_AW_Scene_Floor00_Rubble': 140.0,
             'MI_AW_Scene_Floor07_RubbleAlt': 200.0,
             'MI_AW_Scene_Floor06_InteriorStone': 0.0}
MASK_CODE = Path(__file__).with_name('chapel_threshold.hlsl').read_text()
SCAN_CODE = MASK_CODE + '\n' + Path(__file__).with_name('stone_pavers_projection.hlsl').read_text()
SCAN_ROOT = '/Game/ThreePlayable/Scene/Textures/Cinematic/stone_pavers/T_stone_pavers_'
REPEAT = 'ChapelPaverRepeatCm'
P = ue.MaterialProperty
C = ue.CustomMaterialOutputType
S = ue.MaterialSamplerType
LEGACY = 'Chapel threshold only'
LABEL = 'Chapel threshold scan composite'
PROJECTION = 'Chapel world-aligned stone pavers'
OUTPUTS = (
    (P.MP_BASE_COLOR, '', 'Original', 'Scan', C.CMOT_FLOAT3, -430),
    (P.MP_AMBIENT_OCCLUSION, 'ScanARM', 'Original', 'Scan.x', C.CMOT_FLOAT1, 750),
    (P.MP_ROUGHNESS, 'ScanARM', 'max(Original, 0.80)', 'Scan.y', C.CMOT_FLOAT1, 430),
    (P.MP_NORMAL, 'ScanNormal', 'normalize(float3(Original.xy * 0.75, Original.z))',
     'Scan', C.CMOT_FLOAT3, -1060),
)


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def load(path):
    asset = A.load_asset(path)
    require(asset is not None, f'Missing: {path}')
    return asset


def wire(source, output, target, pin):
    require(L.connect_material_expressions(source, output, target, pin), f'Cannot connect {pin}')


def node(mat, cls, x, y, **properties):
    expr = L.create_material_expression(mat, cls, x, y)
    require(expr is not None, f'Cannot create {cls}')
    for key, value in properties.items():
        expr.set_editor_property(key, value)
    return expr


def pin_list(cls, prop, names):
    pins = []
    for name in names:
        pin = cls()
        pin.set_editor_property(prop, name)
        pins.append(pin)
    return pins


def build_projection(mat, world, repeat, textures):
    binds = [('World', world), ('RepeatCm', repeat)]
    for n, (pin, texture, sampler) in enumerate(textures):
        expr = node(mat, ue.MaterialExpressionTextureObject, 2050, 1210 + n * 200,
                    texture=texture, sampler_type=sampler)
        binds.append((pin, expr))
    outs = pin_list(ue.CustomOutput, 'output_name', ('ScanARM', 'ScanNormal'))
    for pin, kind in zip(outs, (C.CMOT_FLOAT2, C.CMOT_FLOAT3)):
        pin.set_editor_property('output_type', kind)
    custom = node(mat, ue.MaterialExpressionCustom, 2410, 1080,
                  inputs=pin_list(ue.CustomInput, 'input_name', (key for key, _ in binds)),
                  additional_outputs=outs, code=SCAN_CODE, output_type=C.CMOT_FLOAT3,
                  description=PROJECTION)
    for key, expr in binds:
        wire(expr, '', custom, key)
    return custom


def composite_code(legacy, scan):
    return MASK_CODE + f"""
if (entry <= 0.0) return Original;
if (RepeatCm < 1.0) return lerp(Original, {legacy}, entry);
return lerp(Original, {scan}, entry);
"""


def wrap(mat, prop, scan_pin, legacy, scan, output_type, y, world, repeat, projection):
    original = L.get_material_property_input_node(mat, prop)
    output = L.get_material_property_input_node_output_name(mat, prop)
    require(original is not None, f'Missing original input: {prop}')
    if isinstance(original, ue.MaterialExpressionCustom):
        require(original.get_editor_property('description') == LEGACY,
                f'Unexpected original custom expression for {prop}')
        # Migrate the first threshold asset in place, reusing its Original input.
        wrapper = original
        original = L.get_inputs_for_material_expression(mat, wrapper)[0]
        require(original is not None, f'No legacy original input: {prop}')
        output = L.get_input_node_output_name_for_material_expression(wrapper, original)
        require(output is not None, f'No legacy original output: {prop}')
    else:
        wrapper = node(mat, ue.MaterialExpressionCustom, 2940, y)
    wrapper.set_editor_property('description', LABEL)
    wrapper.set_editor_property('inputs', pin_list(ue.CustomInput, 'input_name',
                                                   ('Original', 'World', 'RepeatCm', 'Scan')))
    wrapper.set_editor_property('output_type', output_type)
    wrapper.set_editor_property('code', composite_code(legacy, scan))
    wire(original, output, wrapper, 'Original')
    require(L.get_inputs_for_material_expression(mat, wrapper)[0] is not None,
            f'No original connection: {prop}')
    wire(world, '', wrapper, 'World')
    wire(repeat, '', wrapper, 'RepeatCm')
    wire(projection, scan_pin, wrapper, 'Scan')
    require(L.connect_material_property(wrapper, '', prop), f'Cannot connect {prop}')


def parameters(instance):
    getters = [(L.get_scalar_parameter_names, L.get_material_instance_scalar_parameter_value),
               (L.get_vector_parameter_names, L.get_material_instance_vector_parameter_value),
               (L.get_texture_parameter_names, L.get_material_instance_texture_parameter_value)]
    values = {}
    for names, get in getters:
        for key in names(instance):
            value = get(instance, key)
            if isinstance(value, ue.Object):
                value = value.get_path_name()
            elif isinstance(value, ue.LinearColor):
                value = (value.r, value.g, value.b, value.a)
            values[str(key)] = value
    return values


def main():
    base = load(BASE)
    receivers = [load(ROOT + name) for name in RECEIVERS]
    before = [parameters(i) for i in receivers]
    for i in receivers:
        require(i.get_editor_property('parent').get_path_name().split('.')[0] in (BASE, FINISH),
                f'Unexpected parent: {i.get_path_name()}')
    # Hard references to already imported, cookable Web textures. Do not edit them.
    textures = [('DiffuseScan', load(SCAN_ROOT + 'diff'), S.SAMPLERTYPE_COLOR),
                ('ARMScan', load(SCAN_ROOT + 'arm'), S.SAMPLERTYPE_MASKS),
                ('NormalScan', load(SCAN_ROOT + 'nor'), S.SAMPLERTYPE_NORMAL)]
    for (_, asset, _), srgb in zip(textures, (True, False, False)):
        require(isinstance(asset, ue.Texture2D) and asset.get_editor_property('srgb') == srgb and
                not asset.get_editor_property('virtual_texture_streaming'),
                f'Unexpected scan texture settings: {asset.get_name()}')
    require(not textures[2][1].get_editor_property('flip_green_channel'), 'Expected OpenGL scan normal')

    finish = load(FINISH) if A.does_asset_exist(FINISH) else A.duplicate_asset(BASE, FINISH)
    require(finish is not None, f'Cannot create {FINISH}')
    rough = L.get_material_property_input_node(finish, P.MP_ROUGHNESS)
    ready = isinstance(rough, ue.MaterialExpressionCustom) and rough.get_editor_property('description') == LABEL
    changed = False
    if not ready:
        world = node(finish, ue.MaterialExpressionWorldPosition, 2060, 840)
        repeat = node(finish, ue.MaterialExpressionScalarParameter, 2050, 1000,
                      parameter_name=REPEAT, default_value=0.0)
        projection = build_projection(finish, world, repeat, textures)
        for spec in OUTPUTS:
            wrap(finish, *spec, world, repeat, projection)
        changed = True
    else:
        projection = L.get_inputs_for_material_expression(finish, rough)[3]
        require(isinstance(projection, ue.MaterialExpressionCustom) and
                projection.get_editor_property('description') == PROJECTION, 'Unexpected scan node')
        if projection.get_editor_property('code') != SCAN_CODE:
            projection.set_editor_property('code', SCAN_CODE)
            changed = True
        for prop, _, legacy, scan, _, _ in OUTPUTS:
            wrapper = L.get_material_property_input_node(finish, prop)
            require(isinstance(wrapper, ue.MaterialExpressionCustom) and
                    wrapper.get_editor_property('description') == LABEL and
                    L.get_inputs_for_material_expression(finish, wrapper)[3] == projection,
                    f'Missing scan connection: {prop}')
            code = composite_code(legacy, scan)
            if wrapper.get_editor_property('code') != code:
                wrapper.set_editor_property('code', code)
                changed = True
    usage = ue.MaterialUsage.MATUSAGE_NANITE
    if not L.has_material_usage(finish, usage):
        L.set_material_usage(finish, usage)
        changed = True
    require(L.has_material_usage(finish, usage), 'Missing Nanite usage')
    if changed:
        L.recompile_material(finish)
        require(A.save_loaded_asset(finish, False), f'Cannot save {FINISH}')
    for i, snapshot in zip(receivers, before):
        repeat_cm = RECEIVERS[i.get_name()]
        dirty = i.get_editor_property('parent') != finish
        if dirty:
            L.set_material_instance_parent(i, finish)
        if L.get_material_instance_scalar_parameter_value(i, REPEAT) != repeat_cm:
            L.set_material_instance_scalar_parameter_value(i, REPEAT, repeat_cm)
            dirty = True
        if dirty:
            L.update_material_instance(i)
        require(i.get_editor_property('parent') == finish, f'Cannot reparent {i.get_name()}')
        after = parameters(i)
        require(after.pop(REPEAT, None) == repeat_cm, f'Wrong scale: {i.get_name()}')
        snapshot.pop(REPEAT, None)
        require(after == snapshot, f'Original parameters changed: {i.get_name()}')
        if dirty:
            require(A.save_loaded_asset(i, False), f'Cannot save {i.get_name()}')
        ue.log(f'ASH_THRESHOLD_PAVERS {i.get_name()} repeat_cm={repeat_cm:g} original_parameters={len(snapshot)}')


if __name__ == '__main__':
    main()
