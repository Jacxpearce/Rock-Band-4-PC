// RB4Recomp's own PlaneUtl.hlsl (see Common.hlsl): user clip planes, up to 4.
#ifndef RB4_PLANE_UTL_HLSL
#define RB4_PLANE_UTL_HLSL
#include "Common.hlsl"

struct ClipPlaneSet
{
   float4 planes[4];
   float4 count;  // x: how many are on
};

cbuffer ClipPlanes : register(b2)
{
   ClipPlaneSet gClipPlanes;
};

// Each plane's signed distance (a pixel is kept where all are >= 0); unused planes keep everything.
void EvaluateClipPlanes(ClipPlaneSet clipPlanes, float3 worldPos, out float4 results)
{
   results = 1.0f;
   for (int i = 0; i < 4; ++i)
   {
      if (i < (int)clipPlanes.count.x) results[i] = dot(clipPlanes.planes[i], float4(worldPos, 1.0f));
   }
}
#endif
