#pragma once
// Native PlayerRig owns two 768-square tiles. Frame tags reject holes without a full clear.
RWStructuredBuffer<uint4> ThreadHistory BIND_GROUP(BG_RENDER_PASS);
static const uint HistorySide=768,HistoryHeader=640;
uint historyBase(uint stamp){return (stamp&1u)*(HistorySide*HistorySide+HistoryHeader);}
uint historyPixel(uint2 p){return HistoryHeader+p.x+p.y*HistorySide;}
void saveThreadPose(uint lane){
    uint base=historyBase(uint(PlayerRig[50].w));
    if(lane<628u)ThreadHistory[base+lane]=asuint(PlayerRig[lane]);
    else if(lane<632u)ThreadHistory[base+lane]=asuint(GetWorldToScreenMatrix()[lane-628u]);
    else if(lane==632u)ThreadHistory[base+lane]=asuint(float4(ViewportSize.xy,floor(threadBounds().xy)));
    else if(lane==633u)ThreadHistory[base+lane]=asuint(float4(headLocalDirection(
        normalize(GetCameraPosition()*float3(-1,1,1)-PlayerRig[50].xyz)),0.));
}
float4 historyRow(uint address){return asfloat(ThreadHistory[address]);}
float4 threadHistory(int2 pixel,uint id,float t,float distance,float4 current){
    uint stamp=uint(PlayerRig[50].w);
    uint prev=historyBase(stamp-1),now=historyBase(stamp);
    int2 local=pixel-int2(floor(threadBounds().xy))+int(HistorySide/2);
    if(any(uint2(local)>=HistorySide))return current;
    Trace rest=PlayerRest[uint(PlayerRig[48].x)+id];
    float phase=-1.-rest.n0.w;
    if(phase>=128.)phase-=128.;
    uint lock=rest.n0.w<0.?uint(clamp(phase,0.,63.)):((id>>5)&255u);
    float4 oldTile=historyRow(prev+632);
    float4 refHead=historyRow(prev+50);
    float3 view=headLocalDirection(normalize(GetCameraPosition()*float3(-1,1,1)-PlayerRig[50].xyz));
    float viewMatch=dot(view,historyRow(prev+633).xyz);
    float finish=PlayerRig[54].w;
    if(stamp>1 && uint(refHead.w)==stamp-1 && all(oldTile.xy==ViewportSize.xy) &&
       length(refHead.xyz-PlayerRig[50].xyz)<.5 && viewMatch>.96 &&
       (finish<7. || finish==historyRow(prev+54).w)){
        if(historyRow(prev+48).w!=0. && lock<64u){
            uint base=prev+52+9*lock,k=(id&31u)>>2;
            float4 a=historyRow(base+k),b=historyRow(base+k+1);
            float f=(id&3u)*.25;
            rest.a.xyz+=lerp(a.xyz,b.xyz,f);
            rest.b.xyz+=lerp(a.xyz,b.xyz,f+.25);
            if(k==0u || (lock==0u && k<3u))a.w=0.;
            if(lock==0u && k<2u)b.w=0.;
            float wave=historyRow(prev+61u).w;
            if(wave>1. && max(a.w,b.w)>0.){
                float3 shear=0.;
                if(k>=3u){
                    uint peer=flightNeighbour(historyRow(base).w,phase);
                    shear=flightShear(phase,historyRow(base+7u),historyRow(prev+59u+9u*peer));
                }
                flyThread(rest,id,phase,wave,a,b,historyRow(base+k-1),historyRow(base+min(k+2u,8u)),shear);
            }
        }
        float4 q=float4(lerp(rest.a.xyz,rest.b.xyz,t),1.);
        float4 world=float4(-dot(historyRow(prev+9),q),dot(historyRow(prev+10),q),dot(historyRow(prev+11),q),1.);
        float w=dot(historyRow(prev+631),world);
        float2 xy=float2(dot(historyRow(prev+628),world),dot(historyRow(prev+629),world));
        float2 screen=(xy/max(w,.001)*float2(.5,-.5)+.5)*oldTile.xy-.5;
        float2 uv=screen-oldTile.zw+float(HistorySide/2);
        float4 filtered=0.;
        float mass=0.;
        if(w>.001 && all(screen>=0.) && all(screen<oldTile.xy) && all(uv>=0.) && all(uv<HistorySide-1.)){
            [unroll]for(uint i=0;i<4;i++){
                uint2 ofs=uint2(i&1u,i>>1);
                uint4 tap=ThreadHistory[prev+historyPixel(uint2(uv)+ofs)];
                if(tap.w!=stamp-1 || (tap.z>>24)!=lock)continue;
                float dz=abs(float(tap.z&0xffffffu)*.00025-w);
                float2 weights=1.-abs(frac(uv)-float2(ofs));
                float a=weights.x*weights.y*(1.-smoothstep(.0015,.009,dz));
                filtered+=a*f16tof32(uint4(tap.x,tap.x>>16,tap.y,tap.y>>16));
                mass+=a;
            }
        }
        if(mass>.04){
            float4 prior=filtered/mass;
            float2 border=min(float2(local),float(HistorySide-1)-float2(local));
            float confidence=saturate(min(border.x,border.y)/12.)*.63*mass*smoothstep(.96,.999,viewMatch)*(1.-smoothstep(.07,.42,abs(prior.a-current.a)));
            float4 range=float4(.013+.27*current.rgb,.09);
            current+=clamp(prior-current,-range,range)*confidence;
        }
    }
    uint4 c=f32tof16(current);
    uint key=(lock<<24)|uint(clamp(round(distance*4000.),0.,16777215.));
    ThreadHistory[now+historyPixel(uint2(local))]=uint4(c.x|(c.y<<16),c.z|(c.w<<16),key,stamp);
    return current;
}
