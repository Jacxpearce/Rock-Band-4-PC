// RB4Recomp's own PlaneUtl.hlsl (see Common.hlsl): user clip planes (b3: 4 planes, unused ones keep everything).
#ifndef RB4_PLANE_UTL_HLSL
#define RB4_PLANE_UTL_HLSL
#include "Common.hlsl"

cbuffer ClipPlanes : register(b3)
{
   float4 gClipPlanes[4] : packoffset(c0);
};

void EvaluateClipPlanes(float4 planes[4], float3 worldPos, out float4 results)
{
   for (int i = 0; i < 4; ++i) results[i] = dot(planes[i], float4(worldPos, 1.0f));
}
#endif
