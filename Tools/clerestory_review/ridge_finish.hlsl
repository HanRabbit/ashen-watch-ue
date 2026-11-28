// Weathering anchored in world metres so neighbouring instances do not repeat the
// same streak at the same UV. Multiplicative only: the imported PBR art stays in charge.
struct WeatherNoise {
 float hash(float3 p){p=frac(p*.1031);p+=dot(p,p.yxz+33.33);return frac((p.x+p.y)*p.z);}
 float val(float3 p){float3 i=floor(p),t=frac(p);t=t*t*(3.-2.*t);
 return lerp(lerp(lerp(hash(i),hash(i+float3(1,0,0)),t.x),lerp(hash(i+float3(0,1,0)),hash(i+float3(1,1,0)),t.x),t.y),
             lerp(lerp(hash(i+float3(0,0,1)),hash(i+float3(1,0,1)),t.x),lerp(hash(i+float3(0,1,1)),hash(i+1),t.x),t.y),t.z);}
}; WeatherNoise N;
float3 m = WorldCm*.01;
float broad = N.val(m*.16+float3(3.,9.,2.));
float rivulet = N.val(float3(m.xy*.53, m.z*.057)+broad);
float foot = 1.-smoothstep(20.+6.*broad,49.+3.*broad,m.z);
float ledge=smoothstep(.15,.85,FaceUp);
float wet=saturate((.26+.48*foot+.32*rivulet)*(1.-.45*ledge));
float moss = smoothstep(.42,.73,.66*broad+.34*rivulet)*(.19+.70*ledge)*(.38+.62*foot);
float3 cliff=lerp(float3(.57,.60,.61),float3(.26,.295,.30),wet);
cliff=lerp(cliff,float3(.30,.35,.246),moss*.75);
// Let the tall keep still catch the sky; stop the exposed limewash reading as chalk-white.
float weather=smoothstep(.32,.81,.72*rivulet+.28*broad);
float3 masonry=lerp(float3(.75,.71,.635),float3(.48,.495,.46),weather*(1.-.5*ledge));
return Base * lerp(cliff,masonry,IsKeep);
