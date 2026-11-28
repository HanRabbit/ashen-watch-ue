"""Unlit scenery materials for the a7de377 Three.js scenery snapshot.

The source renderer is intentionally simple: vertex colours carry the baked
palette, UV0 carries the terrain's (rock, cover) biome pair, and a small
periodic RGB texture supplies grain.  The Three shader is evaluated in metres
and uses world-space X/Z.  This module builds equivalent Unreal material graphs
in centimetres.

Only the day snapshot is represented.  The importer does not pass the manifest
``night`` value to this function, so the materials do not try to animate the
night palette or the aperture colour.
"""
from __future__ import annotations

import os
from typing import Iterable, Sequence

import unreal as ue


_MEL = ue.MaterialEditingLibrary
_ASSET = ue.EditorAssetLibrary
_REBUILD_ENV = "AW_SCENERY_REBUILD_MATERIALS"

_KIND_ASSETS = {
    "Land": "M_Scenery_Land",
    "Stone": "M_Scenery_Stone",
    "Roof": "M_Scenery_Roof",
    "Apertures": "M_Scenery_Apertures",
    "FirNear": "M_Scenery_Fir",
    "FirFar": "M_Scenery_Fir",
}


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def _enum_member(enum_name: str, names: Iterable[str], fallback=None):
    """Resolve an Unreal enum while tolerating PyGen naming changes."""
    enum = getattr(ue, enum_name, None)
    if enum is not None:
        for name in names:
            value = getattr(enum, name, None)
            if value is not None:
                return value
    if fallback is not None:
        return fallback
    raise RuntimeError(f"Cannot resolve {enum_name}: {tuple(names)}")


def _rgb(values, default=(1.0, 1.0, 1.0)) -> tuple[float, float, float]:
    if all(hasattr(values, channel) for channel in ("r", "g", "b")):
        return float(values.r), float(values.g), float(values.b)
    try:
        values = tuple(float(v) for v in values)
    except Exception:
        values = ()
    if len(values) < 3:
        values = tuple(default)
    return values[0], values[1], values[2]


def _linear_color(values, default=(1.0, 1.0, 1.0)) -> ue.LinearColor:
    r, g, b = _rgb(values, default)
    return ue.LinearColor(r, g, b, 1.0)


def _custom_output_type(components: int):
    return _enum_member(
        "CustomMaterialOutputType",
        (
            f"CMOT_FLOAT{components}",
            f"CMOT_Float{components}",
        ),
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


def _material_property(name: str):
    return getattr(ue.MaterialProperty, name)


def _expression_name(expression) -> str:
    try:
        return str(expression.get_class().get_name())
    except Exception:
        return ""


class _Graph:
    """Small helper around MaterialEditingLibrary with name-safe connections."""

    def __init__(self, material: ue.Material, grain_texture: ue.Texture2D | None):
        self.material = material
        self.grain_texture = grain_texture

    def node(self, expression_class, x: int, y: int, **properties):
        expression = _MEL.create_material_expression(self.material, expression_class, x, y)
        for name, value in properties.items():
            expression.set_editor_property(name, value)
        return expression

    @staticmethod
    def _input_names(expression) -> list[str]:
        try:
            return [str(n) for n in _MEL.get_material_expression_input_names(expression)]
        except Exception:
            return []

    @staticmethod
    def _output_names(expression) -> list[str]:
        try:
            return [str(n) for n in _MEL.get_material_expression_output_names(expression)]
        except Exception:
            return []

    def connect(self, source, output: str, target, input_name: str):
        """Connect using the real pin names, with fallbacks for PyGen quirks."""
        source_outputs = self._output_names(source)
        target_inputs = self._input_names(target)

        source_candidates = [output]
        for candidate in ("", "RGB", "RGBA", "XYZ", "R", "G", "B", "A"):
            if candidate not in source_candidates:
                source_candidates.append(candidate)
        if source_outputs:
            for candidate in source_outputs:
                if candidate not in source_candidates:
                    source_candidates.append(candidate)

        target_candidates = [input_name]
        for candidate in ("", "None", "Input", "UVs", "Coordinates", "VS"):
            if candidate not in target_candidates:
                target_candidates.append(candidate)
        if target_inputs:
            for candidate in target_inputs:
                if candidate not in target_candidates:
                    target_candidates.append(candidate)

        for src_name in source_candidates:
            for dst_name in target_candidates:
                try:
                    if _MEL.connect_material_expressions(source, src_name, target, dst_name):
                        return
                except Exception:
                    continue
        raise RuntimeError(
            f"Cannot connect {_expression_name(source)}:{output!r} to "
            f"{_expression_name(target)}:{input_name!r}; "
            f"outputs={source_outputs}, inputs={target_inputs}"
        )

    def constant3(self, values, x: int, y: int):
        return self.node(
            ue.MaterialExpressionConstant3Vector,
            x,
            y,
            constant=_linear_color(values),
        )

    def vertex_color(self, x=-1600, y=400):
        return self.node(ue.MaterialExpressionVertexColor, x, y)

    def world_position(self, x=-1600, y=0):
        return self.node(ue.MaterialExpressionWorldPosition, x, y)

    def camera_position(self, x=-1600, y=200):
        return self.node(ue.MaterialExpressionCameraPositionWS, x, y)

    def texture_coordinate(self, x=-1600, y=-200):
        return self.node(ue.MaterialExpressionTextureCoordinate, x, y, coordinate_index=0)

    def custom(
        self,
        description: str,
        input_names: Sequence[str],
        code: str,
        components: int,
        x: int,
        y: int,
    ):
        expression = self.node(ue.MaterialExpressionCustom, x, y)
        inputs = []
        for name in input_names:
            custom_input = ue.CustomInput()
            custom_input.set_editor_property("input_name", name)
            inputs.append(custom_input)
        expression.set_editor_property("inputs", inputs)
        expression.set_editor_property("output_type", _custom_output_type(components))
        expression.set_editor_property("description", description)
        expression.set_editor_property("code", code)
        return expression

    def texture_sample(self, coordinates, x: int, y: int):
        require(self.grain_texture is not None, "Scenery grain texture is missing")
        sample = self.node(
            ue.MaterialExpressionTextureSample,
            x,
            y,
            texture=self.grain_texture,
            sampler_type=_linear_sampler(),
        )
        self.connect(coordinates, "", sample, "Coordinates")
        return sample

    def mask(self, source, r=False, g=False, b=False, a=False, x=-1200, y=0):
        mask = self.node(ue.MaterialExpressionComponentMask, x, y)
        mask.set_editor_property("r", bool(r))
        mask.set_editor_property("g", bool(g))
        mask.set_editor_property("b", bool(b))
        mask.set_editor_property("a", bool(a))
        self.connect(source, "", mask, "Input")
        return mask

    def output(self, expression, material_property="MP_EMISSIVE_COLOR"):
        require(
            _MEL.connect_material_property(
                expression, "", _material_property(material_property)
            ),
            f"Cannot connect scenery material output {material_property}",
        )


def _aerial_lines(density: str, drift: str = "0.5") -> str:
    """Inline the day branch of the Three landAir() helper."""
    return f"""
    float distanceMeters = length((WP - CAM) * 0.01);
    float low = exp(-max(p.y - 4.0, 0.0) * 0.042);
    float cloudBank = exp(-abs(p.y - 18.0) * 0.083);
    float join = smoothstep(53.0, 173.0, distanceMeters);
    float veil = (low * (0.045 + 0.10 * {drift})
        + cloudBank * smoothstep(0.24, 0.75, {drift}) * 0.13) * join;
    float distanceHaze = smoothstep(74.0, 572.0, distanceMeters) * 0.81;
    float airAmount = min(0.94, (distanceHaze + veil) * {density});
    base = lerp(base, AIR, airAmount);
    """


def _common_terms(graph: _Graph, air, params):
    wp = graph.world_position()
    cam = graph.camera_position()
    vc = graph.vertex_color()
    tint = graph.constant3(params.get("color", (1.0, 1.0, 1.0)), -1600, 700)
    air_color = graph.constant3(air, -1600, 1000)
    return wp, cam, vc, tint, air_color


def _build_land(graph: _Graph, air, params):
    wp, cam, vc, tint, air_color = _common_terms(graph, air, params)
    uv0 = graph.texture_coordinate()
    biome = graph.mask(uv0, r=True, g=True, x=-1350, y=-250)

    uv = graph.custom(
        "AW land mottle UV",
        ("WorldPos",),
        """
        float3 p = float3(WorldPos.x * 0.01, WorldPos.z * 0.01, WorldPos.y * 0.01);
        return float4(p.xz * 0.044, float2(0.0, 0.0));
        """,
        4,
        -1350,
        -500,
    )
    graph.connect(wp, "XYZ", uv, "WorldPos")
    mottle = graph.texture_sample(graph.mask(uv, r=True, g=True, x=-1150, y=-500), -950, -500)

    uv2 = graph.custom(
        "AW land seam and crown UV",
        ("WorldPos", "Mottle"),
        """
        float3 p = float3(WorldPos.x * 0.01, WorldPos.z * 0.01, WorldPos.y * 0.01);
        float2 seam = float2((p.x * 0.73 + p.z * 0.48) * 0.043,
                             (p.y + p.z * 0.27 + p.x * 0.15) * 0.114);
        seam.y += Mottle.b * 0.19;
        float2 crowns = p.xz * 0.34;
        return float4(seam, crowns);
        """,
        4,
        -1350,
        -700,
    )
    graph.connect(wp, "XYZ", uv2, "WorldPos")
    graph.connect(mottle, "", uv2, "Mottle")
    seam_uv = graph.mask(uv2, r=True, g=True, x=-1150, y=-700)
    crown_uv = graph.mask(uv2, b=True, a=True, x=-1150, y=-850)
    seam = graph.texture_sample(seam_uv, -950, -700)
    crowns = graph.texture_sample(crown_uv, -950, -850)

    uv3 = graph.custom(
        "AW land joint and drift UV",
        ("WorldPos", "Mottle"),
        """
        float3 p = float3(WorldPos.x * 0.01, WorldPos.z * 0.01, WorldPos.y * 0.01);
        float2 seam = float2((p.x * 0.73 + p.z * 0.48) * 0.043,
                             (p.y + p.z * 0.27 + p.x * 0.15) * 0.114);
        seam.y += Mottle.b * 0.19;
        float2 joints = seam * float2(3.1, 0.37) + 0.28;
        float2 drift = p.xz * 0.005;
        return float4(joints, drift);
        """,
        4,
        -1350,
        -1000,
    )
    graph.connect(wp, "XYZ", uv3, "WorldPos")
    graph.connect(mottle, "", uv3, "Mottle")
    joint_uv = graph.mask(uv3, r=True, g=True, x=-1150, y=-1000)
    drift_uv = graph.mask(uv3, b=True, a=True, x=-1150, y=-1150)
    joints = graph.texture_sample(joint_uv, -950, -1000)
    drift = graph.texture_sample(drift_uv, -950, -1150)

    final = graph.custom(
        "AW scenery land",
        ("VC", "WP", "CAM", "TINT", "AIR", "BIOME", "MOTTLE", "SEAM", "JOINTS", "CROWN", "DRIFT"),
        """
        float3 p = float3(WP.x * 0.01, WP.z * 0.01, WP.y * 0.01);
        float3 base = VC.rgb * TINT.rgb;
        float3 mottling = MOTTLE.rgb;
        float seams = SEAM.g;
        float joints = JOINTS.r;
        float crowns = CROWN.g;
        base *= lerp(0.68, 1.29, mottling.r)
            * lerp(1.0, lerp(0.62, 1.28, seams) * lerp(0.63, 1.26, joints), BIOME.r);
        base *= lerp(1.0, lerp(0.52, 1.23, crowns), BIOME.g);
        float drift = DRIFT.b;
        """ + _aerial_lines("1.0", "drift") + """
        return base;
        """,
        3,
        -350,
        -250,
    )
    for name, source in (
        ("VC", vc), ("WP", wp), ("CAM", cam), ("TINT", tint), ("AIR", air_color),
        ("BIOME", biome), ("MOTTLE", mottle), ("SEAM", seam), ("JOINTS", joints),
        ("CROWN", crowns), ("DRIFT", drift),
    ):
        graph.connect(source, "", final, name)
    graph.output(final)


def _build_stone(graph: _Graph, air, params):
    wp, cam, vc, tint, air_color = _common_terms(graph, air, params)

    uv = graph.custom(
        "AW stone grain UV",
        ("WorldPos",),
        """
        float3 p = float3(WorldPos.x * 0.01, WorldPos.z * 0.01, WorldPos.y * 0.01);
        float2 grain = float2(p.x * 0.09 + p.y * 0.047,
                              p.z * 0.09 + p.y * 0.047);
        float2 age = float2((p.x + p.y * 0.15) * 0.025,
                            (p.z + p.y * 0.08) * 0.025);
        return float4(grain, age);
        """,
        4,
        -1350,
        -500,
    )
    graph.connect(wp, "XYZ", uv, "WorldPos")
    grain_uv = graph.mask(uv, r=True, g=True, x=-1150, y=-500)
    age_uv = graph.mask(uv, b=True, a=True, x=-1150, y=-700)
    grain = graph.texture_sample(grain_uv, -950, -500)
    age = graph.texture_sample(age_uv, -950, -700)

    final = graph.custom(
        "AW scenery stone",
        ("VC", "WP", "CAM", "TINT", "AIR", "GRAIN", "AGE"),
        """
        float3 p = float3(WP.x * 0.01, WP.z * 0.01, WP.y * 0.01);
        float3 base = VC.rgb * TINT.rgb;
        float3 norm = abs(cross(ddx(p), ddy(p)));
        float2 brick = float2(norm.x > norm.z ? p.z : p.x, p.y) * float2(0.72, 1.44);
        brick.x += fmod(floor(brick.y), 2.0) * 0.5;
        float2 aa = max(abs(ddx(brick)) + abs(ddy(brick)), float2(0.001, 0.001));
        float2 cell = abs(frac(brick) - 0.5);
        float2 mortar = smoothstep(float2(0.465, 0.465) - aa,
                                   float2(0.49, 0.49) + aa, cell);
        base *= lerp(0.80, 1.24, GRAIN.r) * lerp(0.74, 1.09, AGE.b)
            * (1.0 - max(mortar.x * 0.52, mortar.y) * 0.20);
        """ + _aerial_lines("0.80") + """
        return base;
        """,
        3,
        -350,
        -250,
    )
    for name, source in (
        ("VC", vc), ("WP", wp), ("CAM", cam), ("TINT", tint), ("AIR", air_color),
        ("GRAIN", grain), ("AGE", age),
    ):
        graph.connect(source, "", final, name)
    graph.output(final)


def _build_roof(graph: _Graph, air, params):
    wp, cam, vc, tint, air_color = _common_terms(graph, air, params)
    final = graph.custom(
        "AW scenery roof",
        ("VC", "WP", "CAM", "TINT", "AIR"),
        """
        float3 p = float3(WP.x * 0.01, WP.z * 0.01, WP.y * 0.01);
        float3 base = VC.rgb * TINT.rgb;
        """ + _aerial_lines("0.80") + """
        return base;
        """,
        3,
        -300,
        -250,
    )
    for name, source in (("VC", vc), ("WP", wp), ("CAM", cam), ("TINT", tint), ("AIR", air_color)):
        graph.connect(source, "", final, name)
    graph.output(final)


def _build_apertures(graph: _Graph, air, params):
    # MeshBasicMaterial(0x252829, vertexColors) has no fog in the Three source.
    vc = graph.vertex_color()
    tint = graph.constant3(params.get("color", (0.0185, 0.0212, 0.0222)), -1200, 100)
    final = graph.custom(
        "AW scenery apertures",
        ("VC", "TINT"),
        """
        return VC.rgb * TINT.rgb;
        """,
        3,
        -600,
        -100,
    )
    graph.connect(vc, "", final, "VC")
    graph.connect(tint, "", final, "TINT")
    graph.output(final)


def _build_fir(graph: _Graph, air, params):
    wp, cam, vc, tint, air_color = _common_terms(graph, air, params)
    instance_rgb = graph.node(
        ue.MaterialExpressionPerInstanceCustomData3Vector,
        -1200,
        1150,
        data_index=0,
        const_default_value=ue.LinearColor(1.0, 1.0, 1.0, 1.0),
    )
    interpolator = graph.node(ue.MaterialExpressionVertexInterpolator, -950, 1150)
    graph.connect(instance_rgb, "", interpolator, "VS")
    final = graph.custom(
        "AW scenery fir (near/far shared)",
        ("VC", "WP", "CAM", "TINT", "AIR", "INSTANCE"),
        """
        float3 p = float3(WP.x * 0.01, WP.z * 0.01, WP.y * 0.01);
        float3 base = VC.rgb * TINT.rgb * INSTANCE.rgb;
        """ + _aerial_lines("1.0") + """
        return base;
        """,
        3,
        -350,
        -250,
    )
    for name, source in (
        ("VC", vc), ("WP", wp), ("CAM", cam), ("TINT", tint), ("AIR", air_color),
        ("INSTANCE", interpolator),
    ):
        graph.connect(source, "", final, name)
    graph.output(final)


def _build_material(material, kind, params, air, grain_texture):
    material.set_editor_property("two_sided", bool(params.get("twoSided", False)))
    material.set_editor_property("shading_model", _unlit_shading_model())
    if kind in ("FirNear", "FirFar"):
        material.set_editor_property("used_with_instanced_static_meshes", True)

    graph = _Graph(material, grain_texture)
    if kind == "Land":
        _build_land(graph, air, params)
    elif kind == "Stone":
        _build_stone(graph, air, params)
    elif kind == "Roof":
        _build_roof(graph, air, params)
    elif kind == "Apertures":
        _build_apertures(graph, air, params)
    elif kind in ("FirNear", "FirFar"):
        _build_fir(graph, air, params)
    else:
        raise RuntimeError(f"Unknown scenery material kind: {kind}")


def _graph_expressions(material) -> list:
    try:
        return list(_MEL.get_material_expressions(material))
    except Exception as exc:
        raise RuntimeError("Cannot read scenery material graph: " + str(exc)) from exc


def _verify_material(material, kind, params, grain_texture, path):
    require(isinstance(material, ue.Material), "Not a Material: " + path)
    require(
        bool(material.get_editor_property("two_sided")) == bool(params.get("twoSided", False)),
        "Two-sided mismatch: " + path,
    )
    if kind in ("FirNear", "FirFar"):
        require(
            bool(material.get_editor_property("used_with_instanced_static_meshes")),
            "Fir material must support instanced static meshes: " + path,
        )

    try:
        model = material.get_editor_property("shading_model")
        require("unlit" in str(model).lower() or int(model) == 0, "Expected unlit: " + path)
    except RuntimeError:
        raise
    except Exception:
        pass

    output = _MEL.get_material_property_input_node(material, _material_property("MP_EMISSIVE_COLOR"))
    require(output is not None, "Missing emissive output: " + path)
    require(_expression_name(output) == "MaterialExpressionCustom", "Unexpected emissive node: " + path)

    expressions = _graph_expressions(material)
    custom = [e for e in expressions if _expression_name(e) == "MaterialExpressionCustom"]
    require(custom, "Missing custom expressions: " + path)

    # Do not infer this from HLSL text: Roof intentionally uses WP in its
    # custom node without spelling out "WorldPos".  The graph node is the
    # authoritative signal (and keeps the check valid for future code edits).
    if kind in ("Land", "Stone", "Roof", "FirNear", "FirFar"):
        require(
            any(_expression_name(e) == "MaterialExpressionWorldPosition" for e in expressions),
            "Missing WorldPosition node: " + path,
        )

    if kind == "Apertures":
        # MeshBasicMaterial(0x252829, vertexColors): tint * vertex colour,
        # with no WorldPosition/aerial dependence.
        require(
            any(_expression_name(e) == "MaterialExpressionVertexColor" for e in expressions),
            "Apertures material is missing vertex colour: " + path,
        )
        require(
            any(_expression_name(e) == "MaterialExpressionConstant3Vector" for e in expressions),
            "Apertures material is missing its linear base colour: " + path,
        )

    if kind in ("Land", "Stone"):
        require(grain_texture is not None, "Missing grain texture: " + path)
        has_grain = any(
            _expression_name(e) == "MaterialExpressionTextureSample"
            and e.get_editor_property("texture") == grain_texture
            for e in expressions
        )
        require(has_grain, "Grain texture is not referenced: " + path)

    if kind == "Land":
        require(
            any(_expression_name(e) == "MaterialExpressionTextureCoordinate" for e in expressions),
            "Land material is missing UV0 biome lookup: " + path,
        )
    if kind in ("FirNear", "FirFar"):
        require(
            any(_expression_name(e) == "MaterialExpressionPerInstanceCustomData3Vector" for e in expressions),
            "Fir material is missing per-instance RGB: " + path,
        )
        require(
            any(_expression_name(e) == "MaterialExpressionVertexInterpolator" for e in expressions),
            "Fir material is missing vertex interpolator: " + path,
        )


def get_material(kind, params, air, grain_texture, folder, verify_only):
    """Create/reuse one scenery material; verify_only performs no writes."""
    require(kind in _KIND_ASSETS, "Unknown scenery material kind: " + str(kind))
    require(folder, "Scenery material folder is empty")
    params = params or {}
    if kind in ("Land", "Stone"):
        require(grain_texture is not None, "Land/Stone scenery requires the linear grain texture")

    material_dir = str(folder).rstrip("/") + "/Materials"
    asset_name = _KIND_ASSETS[kind]
    path = f"{material_dir}/{asset_name}"

    if verify_only:
        require(_ASSET.does_asset_exist(path), "Missing scenery material: " + path)
        material = _ASSET.load_asset(path)
        require(isinstance(material, ue.Material), "Not a Material: " + path)
        _verify_material(material, kind, params, grain_texture, path)
        ue.log(f"SCENERY_MATERIAL_CHECK {kind}: {path}")
        return material

    material = None
    if _ASSET.does_asset_exist(path):
        material = _ASSET.load_asset(path)
        require(isinstance(material, ue.Material), "Existing asset is not a Material: " + path)
        if os.environ.get(_REBUILD_ENV) != "1":
            _verify_material(material, kind, params, grain_texture, path)
            ue.log(f"SCENERY_MATERIAL_REUSE {kind}: {path}")
            return material
        _MEL.delete_all_material_expressions(material)
    else:
        material = ue.AssetToolsHelpers.get_asset_tools().create_asset(
            asset_name,
            material_dir,
            ue.Material,
            ue.MaterialFactoryNew(),
        )
        require(material is not None, "Cannot create scenery material: " + path)

    _build_material(material, kind, params, air, grain_texture)
    errors = _MEL.recompile_material(material)
    require(not errors, "Material compile failed: " + path + "\n" + "\n".join(str(e) for e in errors))
    require(_ASSET.save_loaded_asset(material, False), "Cannot save scenery material: " + path)
    _verify_material(material, kind, params, grain_texture, path)
    ue.log(f"SCENERY_MATERIAL_BUILT {kind}: {path}")
    return material
