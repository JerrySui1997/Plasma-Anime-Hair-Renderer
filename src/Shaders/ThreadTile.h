#pragma once
// Leave the scene at native resolution. Very large grooms can use the full viewport.
uint2 threadExtent(){return max(uint2(ViewportSize.xy),uint2(2048,2048));}
uint threadBase(){return threadExtent().x*threadExtent().y;}
static const uint HairMapSize=256u, HairPairs=12u;
uint shadowAddress(uint2 xy,uint pair){
    return threadBase()+xy.x+(xy.y+pair*HairMapSize)*HairMapSize;
}
uint layerBase(){return threadBase()+HairPairs*HairMapSize*HairMapSize;}
uint strandIndex(uint2 p){return p.x+p.y*threadExtent().x;}
