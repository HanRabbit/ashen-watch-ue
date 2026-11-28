"""Build the distant-scenery materials used by AAshDistantSceneryOverlay.

These assets are new and live only under /Game/ThreePlayable/DistantScenery.
The ThreeOriginal materials are never edited or recompiled.  The material is
unlit like the Web MeshBasicMaterial, but its emissive result is wrapped in
UE's EyeAdaptationInverse so the authored linear colour is stable under the
scene's automatic exposure instead of clipping to snow-white.
"""
from __future__ import annotations

import os
from typing import Iterable, Sequence

import unreal as ue

MATERIAL_DEST = "/Game/ThreePlayable/DistantScenery/Materials"
REBUILD_ENV = "AW_DISTANT_SCENERY_REBUILD"

ASSET = ue.EditorAssetLibrary
MEL = ue.MaterialEditingLibrary
ASSET_TOOLS = ue.AssetToolsHelpers.get_asset_tools()

FALLBACK_AIR = (0.21156555, 0.25246403, 0.30209858)


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def _enum_member(enum_name: str, names: Iterable[str], fallback=None):
    enum = getattr(ue, enum_name, None)
    if enum is not None:
        for name in names:
            value = getattr(enum, name, None)
            if value is not None:
                return value
    if fallback is not None:
        return fallback
    raise RuntimeError(f"Cannot resolve {enum_name}: {tuple(names)}")


def _custom_output_type(components: int):
    return _enum_member(
        "CustomMaterialOutputType",
        (f"CMOT_FLOAT{components}", f"CMOT_Float{components}"),
        fallback=max(0, components - 1),
    )


def _linear_sampler():
    return _enum_member(
        "MaterialSamplerType",
        ("SAMPLERTYPE_LINEAR_COLOR", "SAMPLERTYPE_LinearColor"),
    )


def _unlit_shading_model():
    return _enum_member(
        "MaterialShadingModel",
        ("MSM_UNLIT", "MSM_Unlit"),
        fallback=0,
    )


def _property(name: str):
    return getattr(ue.MaterialProperty, name)


def _expression_name(expression) -> str:
    try:
        return str(expression.get_class().get_name())
    except Exception:
        return ""


class Graph:
    def __init__(self, material, grain):
        self.material = material
        self.grain = grain

    def node(self, expression_class, x: int, y: int, **properties):
        expression = MEL.create_material_expression(self.material, expression_class, x, y)
        require(expression is not None, f"Cannot create {expression_class.__name__}")
        for name, value in properties.items():
            expression.set_editor_property(name, value)
        return expression

    @staticmethod
    def inputs(expression) -> list[str]:
        try:
            return [str(name) for name in MEL.get_material_expression_input_names(expression)]
        except Exception:
            return []

    @staticmethod
    def outputs(expression) -> list[str]:
        try:
            return [str(name) for name in MEL.get_material_expression_output_names(expression)]
        except Exception:
            return []

    def connect(self, source, output: str, target, input_name: str):
        source_candidates = [output]
        for candidate in ("", "RGB", "RGBA", "XYZ", "R", "G", "B", "A", "None"):
            if candidate not in source_candidates:
                source_candidates.append(candidate)
        source_candidates += [name for name in self.outputs(source) if name not in source_candidates]

        target_candidates = [input_name]
        for candidate in ("", "None", "Input", "UVs", "Coordinates", "A", "B",
                          "Alpha", "LightValue", "LightValueInput", "AlphaInput"):
            if candidate not in target_candidates:
                target_candidates.append(candidate)
        target_candidates += [name for name in self.inputs(target) if name not in target_candidates]

        for src in source_candidates:
            for dst in target_candidates:
                try:
                    if MEL.connect_material_expressions(source, src, target, dst):
                        return
                except Exception:
                    continue
        raise RuntimeError(
            f"Cannot connect {_expression_name(source)}:{output!r} -> "
            f"{_expression_name(target)}:{input_name!r}; "
            f"outputs={self.outputs(source)} inputs={self.inputs(target)}")

    def output(self, source, prop_name: str):
        prop = _property(prop_name)
        for candidate in ("", "RGB", "RGBA", "R", "G", "B", "A", "EyeAdaptationInverse"):
            try:
                if MEL.connect_material_property(source, candidate, prop):
                    return
            except Exception:
                continue
        raise RuntimeError(f"Cannot connect {_expression_name(source)} to {prop_name}")

    def vector_parameter(self, name: str, values, x: int, y: int):
        return self.node(
            ue.MaterialExpressionVectorParameter,
            x,
            y,
            parameter_name=name,
            default_value=ue.LinearColor(values[0], values[1], values[2], 1.0),
        )

    def scalar_parameter(self, name: str, value: float, x: int, y: int):
        return self.node(
            ue.MaterialExpressionScalarParameter,
            x,
            y,
            parameter_name=name,
            default_value=value,
        )

    def world_position(self, x=-1800, y=0):
        return self.node(ue.MaterialExpressionWorldPosition, x, y)

    def camera_position(self, x=-1800, y=180):
        return self.node(ue.MaterialExpressionCameraPositionWS, x, y)

    def vertex_color(self, x=-1800, y=360):
        return self.node(ue.MaterialExpressionVertexColor, x, y)

    def texture_coordinate(self, x=-1800, y=-220):
        return self.node(ue.MaterialExpressionTextureCoordinate, x, y, coordinate_index=0)

    def mask(self, source, r=False, g=False, b=False, a=False, x=-1400, y=0):
        mask = self.node(ue.MaterialExpressionComponentMask, x, y)
        mask.set_editor_property("r", bool(r))
        mask.set_editor_property("g", bool(g))
        mask.set_editor_property("b", bool(b))
        mask.set_editor_property("a", bool(a))
        self.connect(source, "", mask, "Input")
        return mask

    def sample(self, uv, x: int, y: int):
        node = self.node(
            ue.MaterialExpressionTextureSample,
            x,
            y,
            texture=self.grain,
            sampler_type=_linear_sampler(),
        )
        self.connect(uv, "", node, "Coordinates")
        return node

    def custom(self, description: str, input_names: Sequence[str], code: str,
               components: int, x: int, y: int):
        node = self.node(ue.MaterialExpressionCustom, x, y)
        inputs = []
        for name in input_names:
            item = ue.CustomInput()
            item.set_editor_property("input_name", name)
            inputs.append(item)
        node.set_editor_property("inputs", inputs)
        node.set_editor_property("output_type", _custom_output_type(components))
        node.set_editor_property("description", description)
        node.set_editor_property("code", code)
        return node


def _common(graph: Graph):
    wp = graph.world_position()
    cam = graph.camera_position()
    vc = graph.vertex_color()
    tint = graph.vector_parameter("Tint", (1.0, 1.0, 1.0), -1600, 700)
    air = graph.vector_parameter("AirColor", FALLBACK_AIR, -1600, 950)
    night = graph.scalar_parameter("NightAmount", 0.0, -1600, 1180)
    density = graph.scalar_parameter("AerialDensity", 1.0, -1600, 1370)
    return wp, cam, vc, tint, air, night, density


def _aerial(density: str = "DENSITY") -> str:
    # Direct port of Three scenery.ts landAir(), but AirColor/NightAmount are
    # live runtime parameters.  Camera and world positions are centimetres.
    return f"""
    float altitude = WP.z * 0.01;
    float night = saturate(NIGHT);
    base = lerp(base, base * float3(0.155, 0.217, 0.330), night);
    float distanceMeters = length((WP - CAM) * 0.01);
    float low = exp(-max(altitude - 4.0, 0.0) * 0.042);
    float cloudBank = exp(-abs(altitude - 18.0) * 0.083);
    float join = smoothstep(53.0, 173.0, distanceMeters);
    float veil = (low * (0.045 + 0.10 * driftValue)
        + cloudBank * smoothstep(0.24, 0.75, driftValue) * 0.13) * join;
    veil *= lerp(1.0, 1.3, night);
    float distanceHaze = smoothstep(74.0, 572.0, distanceMeters) * 0.81;
    float airAmount = min(0.94, (distanceHaze + veil) * {density});
    base = lerp(base, AIR.rgb, airAmount);
    return base;
    """


def _build_land(graph: Graph):
    wp, cam, vc, tint, air, night, density = _common(graph)
    uv0 = graph.texture_coordinate()
    biome = graph.mask(uv0, r=True, g=True, x=-1400, y=-250)

    uv = graph.custom(
        "AW distant land mottle UV", ("WorldPos",),
        """
        float3 p = float3(WorldPos.x * 0.01, WorldPos.z * 0.01, WorldPos.y * 0.01);
        return float4(p.xz * 0.044, float2(0.0, 0.0));
        """, 4, -1400, -520)
    graph.connect(wp, "XYZ", uv, "WorldPos")
    mottle = graph.sample(graph.mask(uv, r=True, g=True, x=-1200, y=-520), -1000, -520)

    uv2 = graph.custom(
        "AW distant land seam/crown UV", ("WorldPos", "Mottle"),
        """
        float3 p = float3(WorldPos.x * 0.01, WorldPos.z * 0.01, WorldPos.y * 0.01);
        float2 seam = float2((p.x * 0.73 + p.z * 0.48) * 0.043,
                             (p.y + p.z * 0.27 + p.x * 0.15) * 0.114);
        seam.y += Mottle.b * 0.19;
        float2 crowns = p.xz * 0.34;
        return float4(seam, crowns);
        """, 4, -1400, -740)
    graph.connect(wp, "XYZ", uv2, "WorldPos")
    graph.connect(mottle, "", uv2, "Mottle")
    seam = graph.sample(graph.mask(uv2, r=True, g=True, x=-1200, y=-740), -1000, -740)
    crown = graph.sample(graph.mask(uv2, b=True, a=True, x=-1200, y=-900), -1000, -900)

    uv3 = graph.custom(
        "AW distant land joint/drift UV", ("WorldPos", "Mottle"),
        """
        float3 p = float3(WorldPos.x * 0.01, WorldPos.z * 0.01, WorldPos.y * 0.01);
        float2 seam = float2((p.x * 0.73 + p.z * 0.48) * 0.043,
                             (p.y + p.z * 0.27 + p.x * 0.15) * 0.114);
        seam.y += Mottle.b * 0.19;
        float2 joints = seam * float2(3.1, 0.37) + 0.28;
        float2 drift = p.xz * 0.005;
        return float4(joints, drift);
        """, 4, -1400, -1060)
    graph.connect(wp, "XYZ", uv3, "WorldPos")
    graph.connect(mottle, "", uv3, "Mottle")
    joints = graph.sample(graph.mask(uv3, r=True, g=True, x=-1200, y=-1060), -1000, -1060)
    drift = graph.sample(graph.mask(uv3, b=True, a=True, x=-1200, y=-1220), -1000, -1220)

    final = graph.custom(
        "AW distant scenery land - live air",
        ("VC", "WP", "CAM", "TINT", "AIR", "NIGHT", "DENSITY", "BIOME",
         "MOTTLE", "SEAM", "JOINTS", "CROWN", "DRIFT"), """
        float3 light = VC.rgb * TINT.rgb;
        light *= lerp(0.68, 1.29, MOTTLE.r)
            * lerp(1.0, lerp(0.62, 1.28, SEAM.g) * lerp(0.63, 1.26, JOINTS.r), BIOME.r);
        light *= lerp(1.0, lerp(0.52, 1.23, CROWN.g), BIOME.g);
        float driftValue = DRIFT.b;
        float3 base = light;
        """ + _aerial() + "\n", 3, -420, -320)

    for name, source in (
        ("VC", vc), ("WP", wp), ("CAM", cam), ("TINT", tint), ("AIR", air),
        ("NIGHT", night), ("DENSITY", density), ("BIOME", biome),
        ("MOTTLE", mottle), ("SEAM", seam), ("JOINTS", joints),
        ("CROWN", crown), ("DRIFT", drift),
    ):
        graph.connect(source, "", final, name)
    return final


def _build_fir(graph: Graph):
    wp, cam, vc, tint, air, night, density = _common(graph)
    instance = graph.node(
        ue.MaterialExpressionPerInstanceCustomData3Vector, -1400, 1500,
        data_index=0, const_default_value=ue.LinearColor(1.0, 1.0, 1.0, 1.0))
    interpolator = graph.node(ue.MaterialExpressionVertexInterpolator, -1150, 1500)
    graph.connect(instance, "", interpolator, "VS")

    final = graph.custom(
        "AW distant fir - live air", ("VC", "WP", "CAM", "TINT", "AIR", "NIGHT",
                                      "DENSITY", "INSTANCE"), """
        float3 base = VC.rgb * TINT.rgb * INSTANCE.rgb;
        float driftValue = 0.5;
        """ + _aerial() + "\n", 3, -420, -260)

    for name, source in (
        ("VC", vc), ("WP", wp), ("CAM", cam), ("TINT", tint), ("AIR", air),
        ("NIGHT", night), ("DENSITY", density), ("INSTANCE", interpolator),
    ):
        graph.connect(source, "", final, name)
    return final


def _build_stone(graph: Graph):
    wp, cam, vc, tint, air, night, density = _common(graph)
    uv = graph.custom(
        "AW distant stone grain UV", ("WorldPos",),
        """
        float3 p = float3(WorldPos.x * 0.01, WorldPos.z * 0.01, WorldPos.y * 0.01);
        float2 grain = float2(p.x * 0.09 + p.y * 0.047,
                              p.z * 0.09 + p.y * 0.047);
        float2 age = float2((p.x + p.y * 0.15) * 0.025,
                            (p.z + p.y * 0.08) * 0.025);
        return float4(grain, age);
        """, 4, -1400, -520)
    graph.connect(wp, "XYZ", uv, "WorldPos")
    grain = graph.sample(graph.mask(uv, r=True, g=True, x=-1200, y=-520), -1000, -520)
    age = graph.sample(graph.mask(uv, b=True, a=True, x=-1200, y=-700), -1000, -700)

    final = graph.custom(
        "AW distant scenery stone - live air", ("VC", "WP", "CAM", "TINT", "AIR",
                                                 "NIGHT", "DENSITY", "GRAIN", "AGE"), """
        float3 p = float3(WP.x * 0.01, WP.z * 0.01, WP.y * 0.01);
        float3 light = VC.rgb * TINT.rgb;
        float3 norm = abs(cross(ddx(p), ddy(p)));
        float2 brick = float2(norm.x > norm.z ? p.z : p.x, p.y) * float2(0.72, 1.44);
        brick.x += fmod(floor(brick.y), 2.0) * 0.5;
        float2 aa = max(abs(ddx(brick)) + abs(ddy(brick)), float2(0.001, 0.001));
        float2 cell = abs(frac(brick) - 0.5);
        float2 mortar = smoothstep(float2(0.465, 0.465) - aa,
                                   float2(0.49, 0.49) + aa, cell);
        light *= lerp(0.80, 1.24, GRAIN.r) * lerp(0.74, 1.09, AGE.b)
            * (1.0 - max(mortar.x * 0.52, mortar.y) * 0.20);
        float driftValue = 0.5;
        float3 base = light;
        """ + _aerial() + "\n", 3, -420, -320)

    for name, source in (
        ("VC", vc), ("WP", wp), ("CAM", cam), ("TINT", tint), ("AIR", air),
        ("NIGHT", night), ("DENSITY", density), ("GRAIN", grain), ("AGE", age),
    ):
        graph.connect(source, "", final, name)
    return final


def _build_roof(graph: Graph):
    wp, cam, vc, tint, air, night, density = _common(graph)
    final = graph.custom(
        "AW distant scenery roof - live air", ("VC", "WP", "CAM", "TINT", "AIR",
                                                "NIGHT", "DENSITY"), """
        float3 base = VC.rgb * TINT.rgb;
        float driftValue = 0.5;
        """ + _aerial() + "\n", 3, -420, -260)
    for name, source in (
        ("VC", vc), ("WP", wp), ("CAM", cam), ("TINT", tint), ("AIR", air),
        ("NIGHT", night), ("DENSITY", density),
    ):
        graph.connect(source, "", final, name)
    return final


def _build_apertures(graph: Graph):
    # Authored slit geometry already contains per-window strengths in vertex RGB.
    vc = graph.vertex_color()
    night = graph.scalar_parameter("NightAmount", 0., -760, 200)
    final = graph.custom("AW distant window embers", ("VC", "NIGHT"), """
        float lit = smoothstep(.34, .88, NIGHT);
        float3 tint = lerp(float3(.0185002,.021219,.0221739),float3(1.,.456411,.114435),lit);
        return VC.rgb * tint * (1.+2.08*lit);
    """, 3, -420, -180)
    graph.connect(vc, "RGB", final, "VC"); graph.connect(night, "", final, "NIGHT")
    return final


BUILDERS = {
    "M_AshDistantSceneryApertures": (_build_apertures, True),
    "M_AshDistantSceneryLand": (_build_land, False),
    "M_AshDistantSceneryFir": (_build_fir, True),
    "M_AshDistantSceneryStone": (_build_stone, False),
    "M_AshDistantSceneryRoof": (_build_roof, False),
}


def _finish_live_air_output(graph: Graph, final):
    inverse = graph.node(ue.MaterialExpressionEyeAdaptationInverse, -160, -260)
    stability = graph.scalar_parameter("ExposureStability", 1.0, -420, 80)
    graph.connect(final, "", inverse, "LightValueInput")
    graph.connect(stability, "", inverse, "AlphaInput")
    graph.output(inverse, "MP_EMISSIVE_COLOR")


def _verify(material, two_sided: bool, path: str):
    require(isinstance(material, ue.Material), f"Not a Material: {path}")
    model = material.get_editor_property("shading_model")
    require("unlit" in str(model).lower() or int(model) == 0, f"Expected unlit: {path}")
    require(bool(material.get_editor_property("two_sided")) == two_sided,
            f"Two-sided mismatch: {path}")
    require(bool(material.get_editor_property("used_with_instanced_static_meshes")),
            f"Material must support ISM: {path}")

    expressions = list(MEL.get_material_expressions(material))
    names = {_expression_name(expression) for expression in expressions}
    if not path.endswith("Apertures"):
        require("MaterialExpressionWorldPosition" in names, f"Missing WorldPosition: {path}")
        require("MaterialExpressionCameraPositionWS" in names, f"Missing CameraPosition: {path}")
    require("MaterialExpressionEyeAdaptationInverse" in names,
            f"Missing EyeAdaptationInverse: {path}")

    parameters = set()
    for expression in expressions:
        if _expression_name(expression) in ("MaterialExpressionVectorParameter",
                                             "MaterialExpressionScalarParameter"):
            parameters.add(str(expression.get_editor_property("parameter_name")))
    for required in (("NightAmount", "ExposureStability") if path.endswith("Apertures") else ("Tint", "AirColor", "NightAmount", "AerialDensity", "ExposureStability")):
        require(required in parameters, f"Missing parameter {required}: {path}")

    output = MEL.get_material_property_input_node(material, _property("MP_EMISSIVE_COLOR"))
    require(output is not None, f"Missing emissive output: {path}")
    require(_expression_name(output) == "MaterialExpressionEyeAdaptationInverse",
            f"Emissive is not exposure-stabilised: {path}")
    ue.log(f"DISTANT_SCENERY_MATERIAL_CHECK {path}")


def ensure_materials(grain, verify_only: bool):
    grain_asset = grain
    results = {}
    for name, (builder, two_sided) in BUILDERS.items():
        path = f"{MATERIAL_DEST}/{name}"
        if verify_only:
            require(ASSET.does_asset_exist(path), f"Missing material: {path}")
            material = ASSET.load_asset(path)
            _verify(material, two_sided, path)
            results[name] = material
            continue

        rebuild = os.environ.get(REBUILD_ENV) == "1"
        if ASSET.does_asset_exist(path) and not rebuild:
            material = ASSET.load_asset(path)
            _verify(material, two_sided, path)
            results[name] = material
            ue.log(f"DISTANT_SCENERY_MATERIAL_REUSE {path}")
            continue

        if ASSET.does_asset_exist(path):
            require(ASSET.delete_asset(path), f"Cannot replace {path}")

        material = ASSET_TOOLS.create_asset(name, MATERIAL_DEST, ue.Material, ue.MaterialFactoryNew())
        require(isinstance(material, ue.Material), f"Cannot create {path}")
        material.set_editor_property("shading_model", _unlit_shading_model())
        material.set_editor_property("two_sided", two_sided)
        material.set_editor_property("used_with_instanced_static_meshes", True)

        graph = Graph(material, grain_asset)
        final = builder(graph)
        _finish_live_air_output(graph, final)
        errors = MEL.recompile_material(material)
        require(not errors, f"Material compile failed: {path}\n" + "\n".join(str(e) for e in errors))
        require(ASSET.save_loaded_asset(material, False), f"Cannot save {path}")
        _verify(material, two_sided, path)
        results[name] = material
        ue.log(f"DISTANT_SCENERY_MATERIAL_BUILT {path}")
    return results
