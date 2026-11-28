// Ashen Watch weather sky. Directional projection / two moving decks follow src/render/sky.ts.
// UE CameraVectorWS points TO the camera. Three render-space axes are (UE X, UE Z, UE Y).
struct DeckNoise {
 float hash(float2 p){ p=frac(p*float2(123.34,456.21)); p+=dot(p,p+45.32);return frac(p.x*p.y); }
 float2 field(float2 p,float2 towards){float2 i=floor(p),f=frac(p),t=f*f*(3-2*f);
  float a=hash(i),b=hash(i+float2(1,0)),c=hash(i+float2(0,1)),d=hash(i+1);
  return float2(lerp(lerp(a,b,t.x),lerp(c,d,t.x),t.y),dot(6*f*(1-f)*float2(lerp(b-a,d-c,t.y),lerp(c-a,d-b,t.x)),towards)); }
 float2 deck(float2 p,float2 k){float2 n=0,w=.57;[unroll] for(int i=0;i<4;i++){n+=w*field(p,k);p=float2(.94*p.x-.342*p.y,.342*p.x+.94*p.y)*2.03+float2(7.3,11.7);k=float2(.94*k.x-.342*k.y,.342*k.x+.94*k.y);w*=float2(.50,.70);}return n;}
 float fine(float2 p){float n=0,w=.6;[unroll] for(int i=0;i<3;i++){n+=w*field(p,0).x;p=p*2.11+7.3;w*=.5;}return n;}
 float2 windFrame(float2 p){return float2(.8*p.x+.6*p.y,-.6*p.x+.8*p.y);}
}; DeckNoise N;
float3 d=normalize(-ViewRay.xzy), sun=normalize(KeyDirection.xzy);float h=d.y,hh=.02+.5*(h+sqrt(h*h+.006));
float3 col=lerp(Horizon,Zenith,pow(saturate(h),.55));col=lerp(Ground,col,smoothstep(-.25,0.,h));
float facing=saturate(dot(d,sun)), night=smoothstep(.18,.95,Weather.z), window=pow(facing,6)*smoothstep(-.03,.18,h), opening=window*(1-night);
float2 wind=N.windFrame(d.xz);float2 uv=wind/(hh+.33)*float2(2.7,3.9)+float2(2.1,1.7)-Seconds*float2(.004,.0006);
float roll=N.field(uv*.48+float2(8.2,15.9),0).x;
float distant=smoothstep(-.10,0.,h)*(1-smoothstep(.018,.17,h)); col=lerp(col,lerp(Horizon,Dark,(.25+.18*roll)*lerp(1.,.55,night)),.68*distant);
float2 k=N.windFrame(sun.xz)*float2(2.7,3.9);float2 field=N.deck(uv+float2(.22,.86)*(roll-.5),k/max(length(k),.1));
// Frayed stratocumulus edges and a high, wind-combed sheet. Band-limit the extra
// structure near the horizon so TSR never receives subpixel noise on the skyline.
float2 comb=uv*float2(1.75,3.7)+float2(.33,.89)*roll;
float detailWeight=1.-smoothstep(.045,.14,max(length(ddx(comb)),length(ddy(comb))));
float fibres=(N.fine(comb+float2(5.2,17.9))-.53)*detailWeight;
field.x+=.16*fibres;
float fade=smoothstep(-.025,.115,h), depth=field.x-(.535-Weather.x*.2+night*.055), deck=smoothstep(-.025,.145,depth);
float2 veilUV=(wind+float2(0,.20*wind.x))/(hh+.70)*float2(1.8,8.6)+float2(12.4,3.7)-Seconds*float2(.006,.0013);
float veil=smoothstep(.42,.66,N.fine(veilUV))*fade*lerp(.25,.45,night);
col=lerp(col,lerp(lerp(Horizon,Lit,.55),lerp(Zenith,Lit,.21+.27*window),night),veil);
float shade=smoothstep(.025,.24,depth+.20*field.y), shoulder=(1-shade)*smoothstep(.025,.42,-field.y);
float opacity=deck*fade*lerp(.93,.64,night)*(1-.32*opening);
float light=.16*fibres*(1.-.7*night)+lerp(.36,.14,night)-lerp(.16,.09,night)*shade+shoulder*lerp(.36,.53,night)+opening*(.38-.15*shade);
col=lerp(col,lerp(Dark,Lit,light)+KeyColor*Weather.y*4*deck*(1-deck)*shoulder*pow(facing,16)*lerp(.21,.09,night),opacity);
// On the far ridge, virga trails from the underside of the overcast into
// clearer air below. Anchor the bank in sky directions; no camera cards and
// no veil on geometry. The clear break toward the daytime key stays luminous.
float dayWeather=1.-smoothstep(.015,.18,Weather.z);
float bank=dot(d.xz,normalize(float2(.84,.54)));
float fetch=dot(d.xz,float2(-.54,.84));
float2 driftUV=float2(fetch*4.6+h*1.9-Seconds*.0009, h*1.7+2.5);
float swale=N.field(driftUV+float2(12.3,5.1),0).x;
float trailing=N.field(driftUV*float2(3.2,1.3)+swale,0).x;
float top=.34+.13*(swale-.5), bottom=.014+.11*(trailing-.35);
float rain=smoothstep(.18,.83,bank)*smoothstep(bottom-.095,bottom+.065,h)*(1.-smoothstep(top-.10,top+.07,h));
rain*=smoothstep(.26,.76,.78*swale+.22*trailing)*dayWeather*(1.-opening);
col=lerp(col,Dark*float3(.65,.73,.81),.52*rain);
// A narrow warm break on the sunward sides of the cloud masses, not a
// full-screen colour grade. Deep banks retain their cool rain-bearing base.
float rimBand=deck*(1.-deck)*4.;
col+=dayWeather*KeyColor*float3(.10,.066,.03)*rimBand*shoulder*(.13+.87*window)*fade;
float transmission=(1-opacity)*(1-veil), wing=pow(facing,40), radius=max(Disc.x,.0001), distanceToKey=length(cross(d,sun));
float edge=min(.5*fwidth(distanceToKey),radius*.5), disc=(1-smoothstep(.91*radius-edge,radius+edge,distanceToKey))*step(0.,dot(d,sun))*Disc.y;
float3 east=normalize(cross(abs(sun.y)<.98?float3(0,1,0):float3(0,0,1),sun));
float2 moonUV=float2(dot(d,east),dot(d,cross(sun,east)))/radius;
if(disc>0){float detail=N.fine(moonUV*3.3+11.2);disc*=lerp(.46,1.,smoothstep(.24,.67,detail))*(.72+.28*sqrt(saturate(1-dot(moonUV,moonUV))));}
float glow=Disc.z*((.17*window+.16*opening)*lerp(.68,1.,transmission)+(.88*pow(facing,320)+.18*wing)*smoothstep(0.,1.4,Disc.y)*lerp(.6,1.,transmission));
col+=KeyColor*(glow+disc*transmission+night*veil*wing*(.11*Disc.z+.16*Weather.y));
float2 p=108*d.xz/(1+max(h,0.)),cell=floor(p);float footprint=max(fwidth(p.x),fwidth(p.y)),aa=min(.5*footprint,.20),sr=.085+aa;
float2 center=.34+.32*float2(N.hash(cell+4.3),N.hash(cell+14.1));float star=step(.991,N.hash(cell))*(1-smoothstep(max(0.,.025-aa),sr,length(frac(p)-center)))*pow(.085/sr,2)*(1-smoothstep(.35,.78,footprint));
col+=float3(.23,.30,.41)*star*transmission*transmission*(1-.88*wing)*Weather.z*smoothstep(.08,.36,h);
return max(0.,col);
