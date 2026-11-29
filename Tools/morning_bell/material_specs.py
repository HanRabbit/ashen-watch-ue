"""Metal-safe PBR values for the standalone morning bell.

The shipped graph uses only native UE texture, local-position, smoothstep,
multiply, clamp, interpolation and constant nodes.  It deliberately contains
no connected Custom HLSL, so SM5/SM6 cannot regress to the earlier Metal shader
syntax failure.
"""

MATERIAL_ASSETS = {
    'AshMorningBell_Bronze': ('M_AshMorningBell_Bronze', 'bronze'),
    'AshMorningBell_Inner': ('M_AshMorningBell_Inner', 'inner'),
    'AshMorningBell_Iron': ('M_AshMorningBell_Iron', 'iron'),
    'AshMorningBell_Timber': ('M_AshMorningBell_Timber', 'timber'),
    'AshMorningBell_Rope': ('M_AshMorningBell_Rope', 'rope'),
}

# base color (linear), roughness, metallic, specular
MATERIAL_SPECS = {
    'bronze': ((0.135, 0.064, 0.022), 0.35, 0.92, 0.50),
    'inner': ((0.012, 0.009, 0.006), 0.88, 0.25, 0.50),
    'iron': ((0.028, 0.025, 0.021), 0.64, 0.82, 0.50),
    'timber': ((0.042, 0.024, 0.012), 0.88, 0.00, 0.18),
    'rope': ((0.110, 0.065, 0.032), 0.95, 0.00, 0.15),
}

# Small, broken-up verdigris on the bell shell. The texture supplies soft
# blotches, local Z masks the lip and neck, and the coverage cap keeps clean
# bronze dominant instead of turning the whole bell green.
BRONZE_WEATHERED = {
    'clean_color': (0.135, 0.064, 0.022),
    'patina_color': (0.017, 0.058, 0.047),
    'clean_roughness': 0.35,
    'lip_roughness': 0.20,
    'patina_roughness': 0.82,
    'clean_metallic': 0.92,
    'patina_metallic': 0.16,
    'specular': 0.50,
    'coverage': 0.46,
    'texture_threshold_min': 0.53,
    'texture_threshold_max': 0.76,
    'vertical_min_cm': -87.0,
    'vertical_max_cm': -31.0,
}
