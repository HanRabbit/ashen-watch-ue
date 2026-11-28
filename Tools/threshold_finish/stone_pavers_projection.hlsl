// Web stone_pavers: one square scan every 140 cm (treads) or 200 cm (landing).
// Use the unperturbed mesh normal for projection and the output tangent basis;
// never use PixelNormalWS here (this graph also supplies that normal).
ScanARM = float2(1.0, 0.9);
ScanNormal = float3(0.0, 0.0, 1.0);
#if !USE_FORCE_TEXTURE_MIP
// Evaluate derivatives in uniform control flow, before the spatial early-out.
#if IS_NANITE_PASS
float3 WorldDX = Parameters.WorldPosition_DDX;
float3 WorldDY = Parameters.WorldPosition_DDY;
#else
float3 WorldDX = ddx(World);
float3 WorldDY = ddy(World);
#endif
#endif
[branch]
if (entry <= 0.0 || RepeatCm < 1.0)
    return 0.0;
float3 N = normalize((float3)Parameters.TangentToWorld[2]);
float3 W = abs(N);
W *= W;
W /= max(W.x + W.y + W.z, 1.0e-5);
float3 S = step(0.0, N) * 2.0 - 1.0;
float Scale = rcp(max(RepeatCm, 1.0));
// Phase is locked in world space, not reset per tread or per triangle.
float3 Q = (World - float3(1050, -1650, 0)) * Scale;
// Horizontal surface: Web's +X uphill U, +UE-Y image V. Riser and end
// returns: U walks across each face and V runs downward, never along depth.
float3 U[3] = {float3(0, S.x, 0), float3(-S.y, 0, 0), float3(1, 0, 0)};
float3 V[3] = {float3(0, 0, -1), float3(0, 0, -1), float3(0, S.z, 0)};
#if !USE_FORCE_TEXTURE_MIP
float3 DX = WorldDX * Scale;
float3 DY = WorldDY * Scale;
#endif
float3 Color = 0.0;
float2 ARM = 0.0;
float3 Slope = 0.0;
[unroll]
for (int Axis = 0; Axis < 3; ++Axis)
{
    float2 UV = float2(dot(Q, U[Axis]), dot(Q, V[Axis]));
#if !USE_FORCE_TEXTURE_MIP
    float2 GX = float2(dot(DX, U[Axis]), dot(DX, V[Axis]));
    float2 GY = float2(dot(DY, U[Axis]), dot(DY, V[Axis]));
    float3 D = Texture2DSampleGrad(DiffuseScan, DiffuseScanSampler, UV, GX, GY).rgb;
    float2 A = Texture2DSampleGrad(ARMScan, ARMScanSampler, UV, GX, GY).rg;
    float3 T = UnpackNormalMap(Texture2DSampleGrad(NormalScan, NormalScanSampler, UV, GX, GY)).xyz;
#else
    float3 D = Texture2DSample(DiffuseScan, DiffuseScanSampler, UV).rgb;
    float2 A = Texture2DSample(ARMScan, ARMScanSampler, UV).rg;
    float3 T = UnpackNormalMap(Texture2DSample(NormalScan, NormalScanSampler, UV)).xyz;
#endif
    Color += W[Axis] * D;
    ARM += W[Axis] * A;
    // Authored OpenGL green points toward decreasing image V. Reorient each
    // map's XY slope before blending; a flat scan must give exactly N.
    Slope += W[Axis] * (T.x * U[Axis] - T.y * V[Axis]) / max(T.z, 0.25);
}
float Landing = step(170.0, RepeatCm);
float3 Tint = lerp(float3(0.96, 0.99, 1.04), float3(1.06, 1.09, 1.14), Landing);
float Gray = dot(Color, float3(0.2126, 0.7152, 0.0722));
float Strength = lerp(0.56, 0.81, Landing);
Slope -= dot(Slope, N) * N;
float Len = length(Slope);
// Soft knee on strong scan slopes, preserving the mortar's small-scale detail.
float Knee = lerp(0.24, 0.20, Landing);
float Excess = max(0.0, Len * Strength - Knee);
float Gain = Strength / (1.0 + Excess);
float3 NewNormal = normalize(N + Gain * Slope);
ScanNormal = normalize(mul((float3x3)Parameters.TangentToWorld, NewNormal));
ScanARM = float2(ARM.r, lerp(0.69, 0.97, ARM.g * lerp(0.87, 0.89, Landing)));
return lerp(Color, Gray.xxx, lerp(0.60, 0.58, Landing)) * Tint;
