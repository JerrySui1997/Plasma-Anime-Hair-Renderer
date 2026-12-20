#include <Shaders/ThreadTile.h>
#include <Shaders/ThreadCore.h>
#include <Shaders/ThreadFlight.h>
#include <Shaders/SunnyProjection.h>
StructuredBuffer<Trace> PlayerRest BIND_GROUP(BG_RENDER_PASS);
StructuredBuffer<float4> PlayerRig BIND_GROUP(BG_RENDER_PASS);

// Millimetres per bin. Preserve the 21-bit segment ID and the empty-key sentinel.
float threadQuantum(){return max(.001,PlayerRig[51].w*1000./1022.);}
float threadDepth(uint key){return (float(key>>21)-1024.)*threadQuantum();}
float3 headPoint(float3 p) {
    float4 q=float4(p,1);
    return float3(dot(PlayerRig[9],q),dot(PlayerRig[10],q),dot(PlayerRig[11],q));
}
float3 headLocalDirection(float3 v) {
    return v.x*PlayerRig[9].xyz+v.y*PlayerRig[10].xyz+v.z*PlayerRig[11].xyz;
}
float4 hairClip(float3 p) {
    return SunnyClip(headPoint(p)*float3(-1,1,1));
}
float3 hairScreen(float4 p) {
    return float3((p.xy/max(.001,p.w)*float2(.5,-.5)+.5)*ViewportSize.xy-.5,p.w*1000.);
}

// Use identical endpoint positions for visibility, deep shadows, tangents and temporal reprojection.
void flyThread(inout Trace s,uint id,float q,float wave,float4 a,float4 b,float4 prev,float4 next,float3 shear){
    uint k=(id&31u)>>2;
    float t=(id&3u)*.25;
    float left=min(a.w*24.,1./6.),right=k==7u?0.:min(b.w*24.,1./6.);
    float4 p=float4(s.a.xyz+flightCurve(prev.xyz,a.xyz,b.xyz,next.xyz,left,right,t),lerp(a.w,b.w,t));
    float4 r=float4(s.b.xyz+flightCurve(prev.xyz,a.xyz,b.xyz,next.xyz,left,right,t+.25),lerp(a.w,b.w,t+.25));
    if(k>=2u){
        uint knot=uint(PlayerRig[48].x)+(id&~3u);
        if(uint(q)==0u && k<4u)prev.w=0.;
        prev.xyz+=PlayerRest[knot-4u].a.xyz;
        a.xyz+=PlayerRest[knot].a.xyz;
        b.xyz+=PlayerRest[knot+3u].b.xyz;
        next.xyz+=PlayerRest[knot+(k<7u?7u:3u)].b.xyz;
        p=flightSpline(p,prev,a,b,next,float(k),t);
        r=flightSpline(r,prev,a,b,next,float(k),t+.25);
    }
    s.a.xyz=p.xyz+threadFlight(id>>5,q,wave,k+t,p.w,shear);
    s.b.xyz=r.xyz+threadFlight(id>>5,q,wave,k+t+.25,r.w,shear);
}

Trace movingThread(Trace s,uint id){
    if(PlayerRig[48].w==0.)return s;
    float q=-1.-s.n0.w;
    if(q>=128.)q-=128.;
    uint base=52u+9u*uint(q);
    uint k=(id&31u)>>2;
    float4 a=PlayerRig[base+k],b=PlayerRig[base+k+1u];
    float t=(id&3u)*.25;
    float3 before=s.b.xyz-s.a.xyz;
    s.a.xyz+=lerp(a.xyz,b.xyz,t);
    s.b.xyz+=lerp(a.xyz,b.xyz,t+.25);
    if(k==0u || (base==52u && k<3u))a.w=0.;
    if(base==52u && k<2u)b.w=0.;
    if(PlayerRig[61].w>1. && max(a.w,b.w)>0.){
        float3 shear=0.;
        if(k>=3u){
            uint peer=flightNeighbour(PlayerRig[base].w,q);
            shear=flightShear(q,PlayerRig[base+7u],PlayerRig[59u+9u*peer]);
        }
        flyThread(s,id,q,PlayerRig[61].w,a,b,PlayerRig[base+k-1],PlayerRig[base+min(k+2u,8u)],shear);
    }
#ifndef THREAD_PROJECT
    float3 swing=cross(normalize(before+.0000001),normalize(s.b.xyz-s.a.xyz+.0000001));
    s.n0.xyz+=cross(swing,s.n0.xyz);
    s.n1.xyz+=cross(swing,s.n1.xyz);
#endif
    return s;
}

// The tile follows integer pixels so moving its origin never shifts the subpixel lattice.
float3 threadBounds(){
    float4 bounds=PlayerRig[51];
    float4 c=hairClip(bounds.xyz);
    float r=bounds.w*max(abs(GetCameraToScreenMatrix()[0][0])*ViewportSize.x,
        abs(GetCameraToScreenMatrix()[1][1])*ViewportSize.y)*.5/max(.001,c.w-bounds.w);
    float2 center=hairScreen(c).xy;
    // Project the sphere off axis using the actual focal length in each dimension.
    float2 axis=c.xy/max(.001,c.w)/float2(GetCameraToScreenMatrix()[0][0],GetCameraToScreenMatrix()[1][1]);
    r*=sqrt(1.+max(axis.x*axis.x,axis.y*axis.y));
    return float3(center,r+3.);
}
void threadGrid(float3 bounds,out int2 origin,out int scale){
    float2 center=bounds.xy;
    float r=bounds.z-3.;
    float fit=(min(threadExtent().x,threadExtent().y)-8.)/max(1.,2.*r);
    scale=clamp(int(fit),1,r<170.?2:3);
    origin=scale==1?int2(0,0):int2(floor(center-float2(threadExtent())*(.5/scale)));
}
bool threadTile(out int2 origin,out int scale,float2 pixel){
    float3 bounds=threadBounds();
    threadGrid(bounds,origin,scale);
    return all(abs(pixel-bounds.xy)<=bounds.z);
}

// CombVela packs equal-width, 32-segment neighbours in quartets. Other exports
// and protected accents keep their original width at every distance.
float2 strandFade(float focal){
    float z=max(.001,hairClip(PlayerRig[51].xyz).w);
    float footprint=.000075*focal/z;
    float pair=1.-smoothstep(.048,.104,footprint);
    float quartet=1.-smoothstep(.032,.062,footprint);
    return float2(pair,quartet);
}
float strandWidth(Trace s,uint id,float2 fade){
    if(s.n0.w > -129. || s.n0.w < -193.)return s.n1.w;
    float pair=fade.x,quartet=fade.y;
    uint lane=(id>>5)&3;
    float weight=(lane&1)?1.-pair:1.+pair;
    weight*=(lane&2)?1.-quartet:1.+quartet;
    return weight*s.n1.w;
}
