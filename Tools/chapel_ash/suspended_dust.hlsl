// Grey's robe and trailing hem are voxelized together, not as two additive cubes.
float3 p = Pos * .02;
float3 v = p * float3(1.24,1.24,1.17);
float3 w = (p-Hem.xyz) * float3(1.49,1.49,2.04);
float edge = 1.-smoothstep(.67,1.,max(max(abs(p.x),abs(p.y)),abs(p.z)));
float body = 1. - smoothstep(.09,1.,dot(v,v));
float hem = 1. - smoothstep(.05,1.,dot(w,w));
float fold = sin(dot(p,float3(2.8,-3.4,5.1)) + .5*sin(4.1*p.z-Seconds*.16) + Seconds*.095);
return Density * edge * (.86+.14*fold) * (body + .60*hem*(1.-.55*body));
