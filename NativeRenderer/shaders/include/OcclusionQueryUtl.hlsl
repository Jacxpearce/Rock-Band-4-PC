// RB4Recomp's own OcclusionQueryUtl.hlsl (see Common.hlsl): how much of a lens flare's source is visible, from
// the pixels its occlusion query counted (params.x: the query's slot, params.y: its pixel count).
#ifndef RB4_OCCLUSION_QUERY_UTL_HLSL
#define RB4_OCCLUSION_QUERY_UTL_HLSL
#include "Common.hlsl"

float CalcOcclusionQueryCoverage(float4 params, StructuredBuffer<uint> coverage)
{
   return saturate((float)coverage[(uint)params.x] / max(params.y, 1.0f));
}
#endif
