#include <Shaders/ThreadTile.h>
// 2 mm in XY, 24 mm along the light. Depth increases away from the sun.
float3 sunSpace(float3 delta,float3 sun){
    float3 x=normalize(cross(float3(0,1,0),sun));
    float3 y=cross(sun,x);
    return float3(float2(dot(delta,x),dot(delta,y))*500.+HairMapSize*.5,
                  (336.-dot(delta,sun)*1000.)/24.);
}
#ifdef THREAD_PROJECT
void shadowDeposit(uint2 xy,uint slice,uint mass){
    uint at=shadowAddress(xy,slice>>1);
    if(slice&1u)InterlockedAdd(ThreadVisibility[at].y,mass);
    else InterlockedAdd(ThreadVisibility[at].x,mass);
}
void castThread(float3 a,float3 b,float diameter){
    float2 span=abs(b.xy-a.xy);
    int steps=clamp(int(ceil(max(span.x,span.y))),1,24);
    uint mass=uint(round(diameter*1024.));
    [loop]for(int j=0;j<steps;j++){
        float3 s=lerp(a,b,(j+.5)/steps);
        if(all(s.xy>=0) && all(s.xy<HairMapSize)){
            // Split between slice centres so a moving strand never jumps a full bin.
            float bin=clamp(s.z-.5,0.,2.*HairPairs-1.);
            uint next=uint(round(frac(bin)*mass));
            shadowDeposit(uint2(s.xy),uint(bin),mass-next);
            if(next>0u)shadowDeposit(uint2(s.xy),uint(bin)+1u,next);
        }
    }
}
#else
StructuredBuffer<uint2> ThreadSamples BIND_GROUP(BG_RENDER_PASS);
float lightMass(uint2 xy,uint slice,float f){
    uint pair=slice>>1;
    uint2 d=ThreadSamples[shadowAddress(xy,pair)];
    if(slice&1u)return lerp(float(d.x),float(d.y),f);
    uint before=pair==0?0:ThreadSamples[shadowAddress(xy,pair-1)].y;
    return lerp(float(before),float(d.x),f);
}
// Integrate only along the path to this receiver. Filter transmission, not density.
float hairTransmission(float3 delta,float3 sun,float bias){
    float3 s=sunSpace(delta,sun);
    s.xy-=.5;
    if(any(s.xy<0.) || any(s.xy>=HairMapSize-1.))return 1.;
    float z=clamp(s.z-bias/24.,0.,float(2*HairPairs));
    uint slice=min(uint(z),2*HairPairs-1u);
    float4 columns;
    [unroll]for(uint i=0;i<4;i++)
        columns[i]=lightMass(uint2(s.xy)+uint2(i&1,i>>1),slice,z-slice);
    float4 lightPass=exp2(-columns*.00136);
    float2 uv=frac(s.xy);
    float2 rows=lerp(lightPass.xz,lightPass.yw,uv.x);
    // Long moving locks leave the head's fixed coverage. Feather transmission across the outer 72 mm.
    float2 edge=min(s.xy,HairMapSize-1.-s.xy);
    return lerp(1.,lerp(rows.x,rows.y,uv.y),smoothstep(0.,36.,min(edge.x,edge.y)));
}
float hairOcclusion(float3 delta,float3 sun,float bias){
    return 1.-hairTransmission(delta,sun,bias);
}
#endif
