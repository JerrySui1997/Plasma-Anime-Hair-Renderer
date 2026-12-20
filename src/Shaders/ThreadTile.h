#pragma once
// Leave the scene at native resolution. Very large grooms can use the full viewport.
uint2 threadExtent(){return max(uint2(ViewportSize.xy),uint2(2048,2048));}
// The contour's second tap can reach 2 x 6 samples beyond a display pixel.
static const int ThreadGuard=12;
int4 threadWindow(int2 origin,int scale){
    return int4(max(0,-origin*scale-ThreadGuard),
                min(int2(threadExtent()),(int2(ViewportSize.xy)-origin)*scale+ThreadGuard));
}
uint threadBase(){return threadExtent().x*threadExtent().y;}
static const uint HairMapSize=256u, HairPairs=12u;
uint shadowAddress(uint2 xy,uint pair){
    return threadBase()+xy.x+(xy.y+pair*HairMapSize)*HairMapSize;
}
uint layerBase(){return threadBase()+HairPairs*HairMapSize*HairMapSize;}
uint strandIndex(uint2 p){return p.x+p.y*threadExtent().x;}
