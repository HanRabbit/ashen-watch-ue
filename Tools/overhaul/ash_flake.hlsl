// Soft ash flake: a thin, ragged, translucent wisp rather than a cut-out disc.
// UV is the engine plane's 0..1 texture coordinate.
float2 p = UV * 2.0 - 1.0;
float a = atan2(p.y, p.x);
float r = length(p);
// Ragged outline that differs per instance through Seed.
float edge = 0.70 + 0.12 * sin(a * 3.0 + Seed * 31.0) + 0.07 * sin(a * 7.0 + Seed * 57.0);
// Density falls off smoothly from the core; no hard rim anywhere.
float t = saturate(1.0 - r / edge);
float body = t * t * (3.0 - 2.0 * t);
// Burnt flakes are uneven: a thinner, patchy interior.
body *= 0.55 + 0.45 * saturate(0.5 + 0.5 * sin(p.x * 5.0 + Seed * 13.0) * sin(p.y * 4.0 - Seed * 7.0));
// Some flakes are barely there.
return body * lerp(0.45, 1.0, Seed);
