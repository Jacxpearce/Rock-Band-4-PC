// RB4Recomp's own NormalMapUtl.hlsl (see Common.hlsl): tangent-space normal maps with two channels (BC5).
#ifndef RB4_NORMAL_MAP_UTL_HLSL
#define RB4_NORMAL_MAP_UTL_HLSL
#include "Common.hlsl"

float3 DecodeNormalMap(float2 xy)
{
   xy = xy * 2.0f - 1.0f;
   return float3(xy.x, -xy.y, sqrt(saturate(1.0f - dot(xy, xy))));  // green points down, as the game's programs read it
}
float3 EncodeNormalMap(float3 n) { return float3(n.x * 0.5f + 0.5f, -n.y * 0.5f + 0.5f, saturate(n.z)); }

// As default_pbr's PS4 program does it: every component scaled, then normalized.
float3 ApplyNormalMapStrength(float3 n, float3 strength) { return normalize(n * strength); }

// Macros, as in Common.hlsl's sampling: no texture or sampler argument.
#define SampleNormalMapBias(t, s, uv, bias) DecodeNormalMap((t).SampleBias((s), (uv), (bias)).xy)
#define SampleNormalMapBiasWithStrength(t, s, uv, bias, strength) \
   ApplyNormalMapStrength(SampleNormalMapBias(t, s, uv, bias), (strength))
#define SampleNormalMapArray(t, s, slice, uv) DecodeNormalMap((t).Sample((s), float3((uv), (slice))).xy)
#endif
