// AniCharacter Strand Studio fitted renderer. Screen pixels are centered on integers.
// Input positions to rasterization are in pixel XY and millimetres of view depth.
struct Trace { float4 a,b,n0,n1; };
#ifdef THREAD_PROJECT
void rasterThread(float3 a,float3 b,uint strand,float diameter,float Mass,float Focal,float Distance,float quantum,int4 window) {
  if(min(a.z,b.z)<1. || any(max(a.xy,b.xy)<window.xy-1) || any(min(a.xy,b.xy)>window.zw))return;
  bool swap=abs(b.y-a.y)>abs(b.x-a.x);
  if(swap) {a.xy=a.yx;b.xy=b.yx;}
  if(b.x<a.x){float3 tmp=a;a=b;b=tmp;}
  float2 slope=(b.yz-a.yz)/max(.0001,b.x-a.x);
  float area=Mass*diameter*Focal*sqrt(1.+slope.x*slope.x)*2./(a.z+b.z);
  int end=min(int(ceil(b.x)),swap?window.w:window.z);
  [loop] for(int p=max(swap?window.y:window.x,int(ceil(a.x)));p<end;p++) {
    float2 yz=a.yz+(p-a.x)*slope;
    int q=int(floor(yz.x));
    // Interpolate reciprocal view depth along the projected segment.
    float u=(p-a.x)/max(.0001,b.x-a.x);
    float depth=a.z*b.z/lerp(b.z,a.z,u);
    uint key=(uint(clamp(round((depth-Distance)/quantum)+1024.,0.,2046.))<<21)|strand;
    float w=frac(yz.x);

    // The game resolves a high-resolution tile. Conserve coverage as a fibre crosses a sample.
    float lower=smoothstep(0.,1.,w);
    deposit(swap?int2(q,p):int2(p,q),key,area*(1.-lower));
    deposit(swap?int2(q+1,p):int2(p,q+1),key,area*lower);
  }
}
#endif
float3 threadColor(uint c) {return float3(c>>16,(c>>8)&255,c&255)/255.;}
float threadOpacity(float density) {return smoothstep(.04,1.06,density);}
