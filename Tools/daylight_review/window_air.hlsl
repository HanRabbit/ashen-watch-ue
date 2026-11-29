// The cube only bounds voxelization. Evaluate the opening in wall-plane
// coordinates carried along the light path, so pitching the path cannot tilt the arch.
float u = saturate(Pos.x * .01 + .5);
float2 q = Pos.yz * .02;
float2 aperture = float2(q.x * Projection.x, dot(q, Projection.yz));

// Horizontal shaft: unshear the cropped world-aligned B1 grid back onto the sky slit.
if (Profile.x < 0.) {
    u = saturate(.5 - Pos.z*.01);
    float2 xy = Pos.xy*.02;
    xy.x = xy.x*Profile.z + Profile.w;
    aperture = (xy - (2.*u - 1.)*Projection.xy)/max(.01, 1. - abs(Projection.xy));
    Profile = float4(.95,.59,.13,1.05);
}
float side = abs(aperture.x);
float crown = aperture.y + (1. - Profile.x) * side * side * (.4 + .6 * side);
float edge = max(max(side, -aperture.y), crown);
float skirt = 1. - smoothstep(1. - Profile.y - .14 * u, 1. + Profile.z * u, edge);

// Broad interleaved folds, not isolated bright motes. Domain-warp the interior density
// rather than the window silhouette. Everything is resolved by the existing froxel grid.
float shear = dot(aperture, float2(3.4, 5.1)) + 2.7*u;
float slip = sin(4.8*u - 2.1*aperture.y - Seconds*.13);
float fold = sin(shear + .84*slip + Seconds*.075);
float wisps = .81 + .26*fold + .12*sin(1.63*shear - 1.13*slip - Seconds*.10);
float along = smoothstep(0., .06, u) * exp2(-Profile.w*u) * (1. - smoothstep(.64, 1., u));
return Density * along * skirt * wisps;
