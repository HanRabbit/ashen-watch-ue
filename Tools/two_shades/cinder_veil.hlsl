// Inputs: U (plane UV), S (ISM seed), T (seconds), K (layer), Coal (style), Op (opacity).
float2 p = U * 2.0 - 1.0;
float s1 = frac(S * 37.17 + .21);
float s2 = frac(S * 83.53 + .63);
float s3 = frac(S * 151.73 + .41);
float coal = saturate(Coal);
float x = p.x;
float y = p.y;
float phase = 6.2831853 * s1;
float alpha;

if (K > 1.5)
{
    // The cross-section of the spine is shared by adjacent cards; only the
    // fringe varies per segment. Feather both ends before the plane's boundary.
    float along = abs(y);
    float tip = 1.0 - smoothstep(.37, .98, along);
    float width = lerp(.33, .47, coal) * lerp(1.0, .68, along);
    float spine = exp2(-3.0 * (x / width) * (x / width));
    float offset = (s2 < .5 ? -.32 : .32) + .09 * sin(3.7 * y + phase);
    float edge = (x - offset) / lerp(.095, .17, coal);
    float fringe = exp2(-2.5 * edge * edge) * (.14 + .13 * s3);
    alpha = tip * (spine * lerp(.83, 1.0, coal) + fringe * (1.0 - smoothstep(.3, .8, along)));
}
else if (K > .5)
{
    // Chipped graphite and burning coal, not identical soft circular dots.
    float slant = x + (s1 - .5) * .66 * y;
    float facet = abs(slant) / lerp(.31, .62, s2) + abs(y + .10 * (s3 - .5)) * lerp(.78, 1.28, s3);
    facet += .12 * sin(4.6 * y + 3.8 * x + phase);
    float chip = 1.0 - smoothstep(.54, .93, facet);
    float core = 1.0 - smoothstep(.05, .61, facet);
    float glow = exp2(-7.0 * x * x - 3.5 * y * y);
    float flicker = .86 + .14 * sin(T * lerp(7.0, 15.0, s3) + phase);
    alpha = lerp(chip * (.63 + .27 * core), (chip * .50 + core * .32 + glow * .17) * flicker, coal);
}
else
{
    // Graphite peels into a fine broken filament; black smoke is wider and
    // asymmetric. Time gently deforms the silhouette, never re-seeds it.
    float flow = phase + T * lerp(.66, 1.37, s2);
    float center = lerp(.10, .24, coal) * sin(lerp(2.8, 4.4, s2) * y + flow)
                 + .07 * sin(y * 7.0 - flow * .61);
    float width = lerp(.14, .37, coal) * lerp(.77, 1.24, s3) * (.64 + .36 * (1.0 - abs(y)));
    float d = (x - center) / width;
    float strand = exp2(-2.5 * d * d);
    float off = (s1 < .5 ? -.23 : .23) + .10 * sin(y * 4.3 - flow);
    float d2 = (x - center - off) / (width * .58);
    float split = exp2(-2.5 * d2 * d2);
    float cut = smoothstep(-.88, .57, sin(y * lerp(4.0, 8.5, s3) + phase));
    alpha = (strand * (.43 + .50 * cut) + .26 * split * (1.0 - cut)) * (1.0 - smoothstep(.26, .98, abs(y)));
}

// Even a long grazing card cannot expose its quad corners / UV boundary.
float edgeFade = 1.0 - smoothstep(.80, .995, max(abs(x), abs(y)));
return saturate(alpha * edgeFade * Op);
