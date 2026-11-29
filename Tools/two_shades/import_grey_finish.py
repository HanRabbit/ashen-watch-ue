"""Headless, repeatable authoring for the Grey-only graphite cloth. The surrounding ash uses M_AW_SuspendedDust."""
from pathlib import Path

import unreal as u


OUT = '/Game/ThreePlayable/TwoShades'
TRIPO = '/Game/ThreePlayable/Characters/TripoAshWraith/tripo_node_98de760c-ac9c-453c-b2be-b4509b500492_'
A = u.EditorAssetLibrary
L = u.MaterialEditingLibrary
P = u.MaterialProperty
E = u.CustomMaterialOutputType


class Graph:
    def __init__(self, name):
        path = f'{OUT}/{name}'
        tools = u.AssetToolsHelpers.get_asset_tools()
        self.material = (A.load_asset(path) if A.does_asset_exist(path) else
                         tools.create_asset(name, OUT, u.Material, u.MaterialFactoryNew()))
        if not isinstance(self.material, u.Material):
            raise RuntimeError(f'Expected a material at {path}')
        self.material.modify()
        L.delete_all_material_expressions(self.material)

    def node(self, kind, x, y, **properties):
        expr = L.create_material_expression(self.material, getattr(u, 'MaterialExpression' + kind), x, y)
        for key, value in properties.items():
            expr.set_editor_property(key, value)
        return expr

    def scalar(self, name, default, x, y):
        return self.node('ScalarParameter', x, y, parameter_name=name, default_value=default)

    @staticmethod
    def connect(source, target, pin, output=''):
        if not L.connect_material_expressions(source, output, target, pin):
            raise RuntimeError(f'Could not connect material input {pin}')

    @staticmethod
    def output(expr, prop, output=''):
        if not L.connect_material_property(expr, output, prop):
            raise RuntimeError(f'Could not connect material property {prop}')

    def custom(self, code, pins, typ, x, y):
        inputs = []
        for name, _, _ in pins:
            item = u.CustomInput()
            item.set_editor_property('input_name', name)
            inputs.append(item)
        expr = self.node('Custom', x, y, code=code, inputs=inputs, output_type=typ)
        for name, source, output in pins:
            self.connect(source, expr, name, output)
        return expr

    def set_usage(self, usage):
        L.set_base_material_usage(self.material, usage, True)
        if not L.has_material_usage(self.material, usage):
            raise RuntimeError(f'Could not enable usage {usage} on {self.material.get_name()}')


def graphite_cloth(albedo_map, normal_map, hem_code):
    g = Graph('M_TripoGreyGraphite')  # Preserve the checked-in Suspension material as a fallback.
    g.material.set_editor_property('blend_mode', u.BlendMode.BLEND_MASKED)
    g.material.set_editor_property('shading_model', u.MaterialShadingModel.MSM_DEFAULT_LIT)
    g.material.set_editor_property('opacity_mask_clip_value', .3333)
    albedo = g.node('TextureSample', -1000, -430, texture=albedo_map,
                    sampler_type=u.MaterialSamplerType.SAMPLERTYPE_COLOR)
    normal = g.node('TextureSample', -1000, 180, texture=normal_map,
                    sampler_type=u.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    luma = g.custom('return saturate(dot(A, float3(.27,.56,.17)));',
                    [('A', albedo, 'RGB')], E.CMOT_FLOAT1, -760, -430)
    # Preserve the bake's shadows, fold variation and wear without inheriting its pale albedo.
    rgb = g.custom('''
float middle = smoothstep(.03,.68,L);
float fibre = smoothstep(.47,.98,L);
return float3(.024,.026,.028) + middle*float3(.073,.075,.077) + fibre*float3(.030,.030,.030);
''', [('L', luma, '')], E.CMOT_FLOAT3, -420, -430)
    g.output(rgb, P.MP_BASE_COLOR)
    weave = g.custom('return normalize(float3(N.xy*.72, max(N.z,.15)));',
                     [('N', normal, 'RGB')], E.CMOT_FLOAT3, -420, 180)
    g.output(weave, P.MP_NORMAL)
    roughness = g.custom('return lerp(.96,.83,smoothstep(.24,.88,L));',
                         [('L', luma, '')], E.CMOT_FLOAT1, -420, 330)
    g.output(roughness, P.MP_ROUGHNESS)
    g.output(g.scalar('ClothSpecular', .10, -420, 480), P.MP_SPECULAR)

    rim = g.node('Fresnel', -1000, -710)
    warning = g.scalar('Warning', 0., -1000, -820)
    # Tiny graphite key and rim at rest; a separate cool rim ramps only with the existing warning.
    emissive = g.custom('''
float key = smoothstep(.04,.81,L);
float edge = pow(saturate(F),.85);
return float3(.008,.0085,.009) + key*float3(.016,.017,.018)
    + edge * (float3(.023,.026,.029) + saturate(Q)*float3(.090,.120,.143));
''', [('L', luma, ''), ('F', rim, ''), ('Q', warning, '')], E.CMOT_FLOAT3, -420, -700)
    g.output(emissive, P.MP_EMISSIVE_COLOR)

    uv = g.node('TextureCoordinate', -1000, 520)
    presence = g.scalar('Presence', 1., -1000, 625)
    opacity = g.custom('''
float b=.44+.23*sin(U.y*48+3*sin(U.x*30))+.12*sin(U.x*89+U.y*53)+.16*sqrt(saturate(A.r));
return saturate((V-b)*7+.45);
''', [('U', uv, ''), ('V', presence, ''), ('A', albedo, 'RGB')], E.CMOT_FLOAT1, -420, 620)
    g.output(opacity, P.MP_OPACITY_MASK)

    rest = g.node('PreSkinnedPosition', -1000, 900)
    floor = g.scalar('RestFloor', 0., -1000, 1010)
    inv_height = g.scalar('InvHeight', .01, -1000, 1120)
    previous = g.node('PreviousFrameSwitch', -710, 1230)
    for i, (name, pin) in enumerate((('HemFlow', 'Current Frame'), ('LastHemFlow', 'Previous Frame'))):
        g.connect(g.node('VectorParameter', -1000, 1230 + i * 110, parameter_name=name), previous, pin)
    drift = g.custom(hem_code, [('Rest', rest, ''), ('HMin', floor, ''), ('InvH', inv_height, ''),
                               ('Flow', previous, '')], E.CMOT_FLOAT3, -420, 900)
    g.output(drift, P.MP_WORLD_POSITION_OFFSET)
    g.set_usage(u.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    return g.material


def main():
    hem_code = Path(__file__).with_name('suspended_hem.hlsl').read_text(encoding='utf-8')
    albedo = A.load_asset(TRIPO + 'BaseColor')
    normal = A.load_asset(TRIPO + 'Normal_Bake')
    if not albedo or not normal:
        raise RuntimeError('Missing the Tripo cloth source textures; no material was modified')
    material = graphite_cloth(albedo, normal, hem_code)
    errors = L.recompile_material(material)
    if errors or not A.save_loaded_asset(material, False):
        raise RuntimeError(f'Could not save {material.get_path_name()}: {errors}')
    u.log('ASH_GREY_FINISH_READY: M_TripoGreyGraphite')


if __name__ == '__main__':
    main()
