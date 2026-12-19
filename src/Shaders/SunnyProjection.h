#pragma once

// At kilometre coordinates the combined matrix rounds away part of the near-plane offset.
// Rebuild perspective Z from view depth, preserving XY jitter and orthographic shadows.
float4 SunnyDepth(float4 clip,float4x4 projection) {
    if(projection._43==1)
        clip.z=mad(clip.w,projection._33,projection._34);
    return clip;
}

float4 SunnyClip(float3 world) {
    return SunnyDepth(mul(GetWorldToScreenMatrix(),float4(world,1)),GetCameraToScreenMatrix());
}
