// Cheap, broad air veil for the authored courtyard walkways.
// This is intentionally a soft low-opacity surface, not a particle or a flake:
// the camera reads one thin sheet of drifting dust instead of individual motes.
float3 q = Pos * .01 + .5;
// Only fade at the apparent silhouette. Fading by XY radius alone removes almost
// the entire shell when viewed horizontally, exactly the ordinary player's eye line.
float3 ray = normalize(Pos-Eye + float3(0,0,.0001));
float chord = abs(dot(normalize(Pos),ray));
float edge = smoothstep(.04,.78,chord);
float vertical = smoothstep(.01, .15, q.z) * (1. - smoothstep(.70, .98, q.z));
float t = Seconds * .055;
float folds = .58 + .20 * sin(5.7 * q.x + 2.3 * q.y - 1.2 * t)
                 + .10 * sin(3.9 * q.y - 6.1 * q.x + .73 * t)
                 + .08 * sin(8.2 * q.z + 1.7 * q.x + .41 * t);
return Density * .105 * edge * vertical * saturate(folds);
