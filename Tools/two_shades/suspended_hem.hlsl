// Rest-space envelope: below the belt, above the bare ankles. No displacement
// on the hood, wrists or feet; only lateral motion, so it cannot change clearance.
float3 q=Rest*InvH; float h=(Rest.z-HMin)*InvH;
float apron=smoothstep(.095,.20,h)*(1.-smoothstep(.28,.59,h));
float flap=sin(1.65*Flow.z-13.*h+5.*q.x-3.*q.y);
float fold=sin(1.17*Flow.z-7.*h-8.*q.x+4.*q.y+.55*flap);
float2 leeward=Flow.xy; float2 crosswind=float2(-leeward.y,leeward.x);
return float3(apron*(leeward*(1.05*flap+.29*fold)+crosswind*.54*fold),0.);
