// RB4Recomp's own OcclusionQueryUtl.hlsl (see Common.hlsl): how much of a lens flare's source is visible, from
// the pixels its occlusion query counted (params.x: the query's slot, params.y: its pixel count).
#ifndef RB4_OCCLUSION_QUERY_UTL_HLSL
#define RB4_OCCLUSION_QUERY_UTL_HLSL
#include "Common.hlsl"

// A macro, as a buffer passed to a function needs variable pointers in SPIR-V. The slot is rounded to the nearest
// (the PS4 program's v_rndne_f32).
#define CalcOcclusionQueryCoverage(params, coverage) \
   saturate((float)(coverage)[(uint)round((params).x)] / max((params).y, 1.0f))
#endif
