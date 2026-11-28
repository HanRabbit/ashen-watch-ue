// UE world centimetres. Three treads x=1050..1140, platform x=1140..1300;
// sill x=1312..1338. Only the opening and aligned strip; not the wider floors.
float3 lo = smoothstep(float3(1044, -1860, -20), float3(1050, -1780, -12), World);
float3 hi = 1.0 - smoothstep(float3(1338, -1520, 46), float3(1360, -1440, 54), World);
float entry = lo.x * lo.y * lo.z * hi.x * hi.y * hi.z;
