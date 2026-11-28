// Project the receiver towards the key onto the moving cloud deck, then evaluate
// the dome's direction field from the courtyard origin. No camera UVs / no texture swimming.
float z = max(KeyDir.z,.14);
float2 intercept = GroundPoint.xy + KeyDir.xy * max(25000. - GroundPoint.z,0.) / z;
float3 ray = normalize(float3(intercept,25000.));
float hh = .02 + .5*(ray.z+sqrt(ray.z*ray.z+.006));
float2 uv = N.windFrame(ray.xy)/(hh+.33)*float2(2.7,3.9)+float2(2.1,1.7)-Seconds*float2(.004,.0006);
float warp = N.field(uv*.48+float2(8.2,15.9),0).x;
float depth = N.deck(uv+float2(.22,.86)*(warp-.5),0).x - (.535-Cover*.2);
// This scene is mostly overcast. Preserve all indirect/skylight and the readability
// of the direct key in umbra; never make a bright patch by multiplying above unity.
return 1. - .38*Strength*smoothstep(-.06,.23,depth);
