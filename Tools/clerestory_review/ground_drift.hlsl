// Density in a pocket of cold air, not an emissive sprite. The unit-cube local
// coordinates stay anchored to the arch; the two broad folds advect downwind.
float3 q=Pos*.01+.5;
float t=Seconds*.064;
float sweep=sin(6.1*q.x-1.6*q.y-t);
float seam=.52+.13*sweep+.06*sin(10.*q.x+1.7*q.y-.61*t);
float crosswind=1.-smoothstep(.06,.43,abs(q.y-seam));
float top=.44+.16*sweep+.09*sin(6.4*q.y+4.*q.x-.73*t);
float lift=(1.-smoothstep(top-.29,top+.32,q.z))*smoothstep(-.02,.065,q.z);
float span=smoothstep(0.,.21,q.x)*(1.-smoothstep(.62,1.,q.x));
float fold=.56+.24*sin(10.*q.x+2.1*q.y-1.3*t)+.15*sin(6.*q.y-2.9*q.x+.55*t);
return Density*span*lift*crosswind*fold;
