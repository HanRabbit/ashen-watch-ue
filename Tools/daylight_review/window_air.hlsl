// Pos is centimetres in the unit cube's own space (+X into the room), NOT view space.
// This is extinction in m^-1, not emissive light: shadows and the renderer's phase
// function determine scattered radiance. Slowly advect structure larger than a froxel.
float u = saturate(Pos.x*.01 + .5);
float2 q = Pos.yz * .02;
float2 radius = lerp(float2(.39,.63),float2(.98,.86),smoothstep(0.,.78,u));
float shape = 1. - smoothstep(.35, 1., length(q/radius));
float drift = Seconds*.085;
float wisps = .84 + .10*sin(dot(Pos,float3(.034,.073,.052))+drift)
                  + .06*sin(dot(Pos,float3(-.019,.105,-.067))-drift*.71);
return Density * shape * smoothstep(0.,.075,u) * (1.-smoothstep(.22,1.,u)) * wisps;
