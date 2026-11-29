// Dew and standing water on exposed masonry and earth. Returns x = dampness, y = puddle.
// W: absolute world position (cm). N: vertex normal (world). Damp: weather collection, 0..1.
float3 p = W;
// Sheltered volumes stay dry: underground bays, the gatehouse, the nave.
bool dry = p.z < -48.0
    || (all(p >= float3(-310.0, -37.0, -30.0)) && all(p <= float3(310.0, 820.0, 491.0)))
    || (all(p >= float3(1330.0, -2230.0, 20.0)) && all(p <= float3(3090.0, -1070.0, 1250.0)));
if (dry || Damp <= 0.001) return float2(0.0, 0.0);
// Cheap value noise in world space (no texture fetch).
float2 q = p.xy;
float n = 0.0, amp = 0.55, f = 1.0 / 260.0;
[unroll] for (int i = 0; i < 3; ++i)
{
    float2 g = floor(q * f), r = frac(q * f);
    r = r * r * (3.0 - 2.0 * r);
    float a = frac(sin(dot(g, float2(127.1, 311.7))) * 43758.5453);
    float b = frac(sin(dot(g + float2(1, 0), float2(127.1, 311.7))) * 43758.5453);
    float c = frac(sin(dot(g + float2(0, 1), float2(127.1, 311.7))) * 43758.5453);
    float d = frac(sin(dot(g + float2(1, 1), float2(127.1, 311.7))) * 43758.5453);
    n += amp * lerp(lerp(a, b, r.x), lerp(c, d, r.x), r.y);
    amp *= 0.5; f *= 2.3;
}
float up = saturate((N.z - 0.55) / 0.35);
// Rising damp on walls: a soft band over the first 80 cm above the court.
float wall = (1.0 - saturate(abs(N.z) * 1.6)) * (1.0 - smoothstep(6.0, 80.0 + 50.0 * n, p.z)) * step(-10.0, p.z);
float damp = saturate(max(up * (0.55 + 0.45 * n), wall * 0.8)) * Damp;
// Standing water only on near-flat ground in the low swales of the noise field.
float flat = saturate((N.z - 0.965) / 0.03);
float puddle = smoothstep(0.66, 0.74, n) * flat * smoothstep(0.35, 0.85, Damp) * step(p.z, 60.0);
return float2(damp, puddle);
