// Imported UV islands follow the individual light; original lead repeats 6 x 5.
// Work in unwrapped cells for pane-to-pane thickness without cloning a whole sheet.
float2 g = Coord * float2(6.,5.);
float course = floor(frac(g.y/5.)*5.);
float bond = course < .5 ? 0. : course < 1.5 ? .04 : course < 2.5 ? .02 : course < 3.5 ? .53 : .52;
g.x += bond;
float2 ij = floor(g);
float r = frac(sin(dot(ij,float2(12.9898,78.233)))*4375.5453);
float2 q = frac(g)-.5;
float cord = sin(9.*q.y + 1.2*sin(4.*q.x+6.*r) + 4.*r);
float heel = smoothstep(.20,.49,max(abs(q.x),abs(q.y)));
float weight=1.-smoothstep(.06,.25,max(length(ddx(g)),length(ddy(g))));
// Average at distance: neither fine striae nor cell edges should sparkle under TSR.
return .074 + weight*(.135*(r-.5)+.022*cord+.021*heel);
