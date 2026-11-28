// The source scan is sampled ONCE on the mesh UVs. Weather modulates the surface;
// it never offsets or cross-fades the joints. World XY in UE = Web world XZ, cm->m.
struct GateWeather {
    float hash(float2 p) { p=frac(p*float2(123.34,456.21)); p+=dot(p,p+45.32); return frac(p.x*p.y); }
    float noise(float2 p) { float2 i=floor(p), f=frac(p); f=f*f*(3-2*f);
        return lerp(lerp(hash(i),hash(i+float2(1,0)),f.x),lerp(hash(i+float2(0,1)),hash(i+1),f.x),f.y); }
    float fbm(float2 p) { return .6*noise(p)+.3*noise(p*2.13+7.7)+.1*noise(p*4.7+3.1); }
    float bay(float2 q,float2 center,float2 axis,float2 invR,float rag) {
        float2 d=q-center; return 1-smoothstep(.52,1.12,length(float2(dot(d,axis),dot(d,float2(-axis.y,axis.x)))*invR)+rag); }
} weather;
float2 w=World.xy*.01, q=w*float2(1,-1);
float macro=weather.fbm(w*.29+3.7), grain=weather.fbm(w*1.08+11.3);
float cavity=1-smoothstep(.74,.93,ARM.r), grit=.68*cavity;
float3 color=lerp(Stone,dot(Stone,float3(.2126,.7152,.0722)),.4)*float3(1.08,1.12,1.20);
color*=lerp(.79,1.19,macro)*lerp(.90,1.08,grain)*lerp(float3(1,1,1),float3(1.13,1.02,.88),smoothstep(.32,.67,grain)*(1-.54*cavity));
float rag=(grain-.49)*.92;
float mat=.83*weather.bay(q,float2(.08,-.45),float2(.12,-.993),float2(.43,.93),rag);
float ash=weather.bay(q,float2(-2.19,-4.55),float2(.48,.877),float2(.67,1.02),rag);
float cover=max(mat*(.38+.52*grain),ash*.60*(.30+.70*grain));
cover=max(cover,cavity*(.12+.25*grain+.40*cover));
float2 uv=.61*float2(dot(w,float2(.91,-.415)),-dot(w,float2(.415,.91)));
// In the brighter UE window bounce the full-resolution leaves read as an outdoor
// leaf carpet. Filter this deposit only (not the stone); preserve mineral faces.
float3 soil=Texture2DSampleBias(Soil,SoilSampler,uv,1.25).rgb;
float soilLum=dot(soil,float3(.30,.60,.10));
float3 earth=lerp(soilLum,soil,.20)*float3(.55,.46,.37);
cover*=lerp(.28,.65,cavity);
// The hearth-side deposit is dry ash, not tracked leaf matter.
earth=lerp(earth,color*.78+float3(.012,.010,.009),saturate(ash));
grit=max(grit,cover*.80);
float wet=.30*smoothstep(.28,.76,grain)*lerp(.42,1.36,max(cavity,grit*.66));
color=lerp(color,earth,cover)*(1-mat*.34*.18)*(1-.37*wet);
float rough=lerp(lerp(.69,.97,.8*ARM.g),.98,grit*.82)-wet*lerp(.12,.065,grit);
return float4(color,lerp(rough,.97-.085*wet,cover));
