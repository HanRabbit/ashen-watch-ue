// The west great light, in centimetres. The original mesh cuts the stone tracery
// and carries the lead cames. Only the glass between them is coloured here.
float2 p = float2(Pos.y + 1650., Pos.z - 797.9);
float west = (1. - smoothstep(2., 8., abs(Pos.x-1338.54))) *
             (1. - smoothstep(186., 190., abs(p.x))) * smoothstep(-3., 1., p.y);
// Four lancet lights: lightly seeded bottle glass in the field with an amber
// selvedge, two tie-bands and silver-stained roundels. Their colours are in
// linear transmittance, not emissive paint. Never tint the room or the sky dome.
float lane = frac((p.x + 186.6) / 93.3);
float localX = (lane-.5)*93.3;
float border = smoothstep(.360,.425,abs(lane-.5));
float tie = 1.-smoothstep(2.4,3.4,min(abs(p.y-73.),abs(p.y-209.)));
float seal = length(float2(localX,p.y-145.));
float ring = 1.-smoothstep(1.55,2.65,abs(seal-16.5));
float foil = abs(localX)+abs(p.y-145.);
float jewel = 1.-smoothstep(7.,9.,foil);
float silver = max(max(border,tie),ring);
float3 field = lerp(float3(.70,.82,.78),float3(.83,.85,.73),smoothstep(.08,.20,Thickness));
float3 glass = lerp(field,float3(.88,.57,.285),silver*.86);
glass=lerp(glass,float3(.37,.55,.53),jewel);
return lerp(float3(.98,.99,.985),glass,west);
