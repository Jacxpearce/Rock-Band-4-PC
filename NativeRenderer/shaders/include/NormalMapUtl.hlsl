// RB4Recomp's own NormalMapUtl.hlsl (see Common.hlsl): tangent-space normal maps with two channels (BC5).
#ifndef RB4_NORMAL_MAP_UTL_HLSL
#define RB4_NORMAL_MAP_UTL_HLSL
#include "Common.hlsl"

float3 DecodeNormalMap(float2 xy)
{
   xy = xy * 2.0f - 1.0f;
   return float3(xy, sqrt(saturate(1.0f - dot(xy, xy))));
}
float3 EncodeNormalMap(float3 n) { return n * 0.5f + 0.5f; }

float3 SampleNormalMapBias(Texture2D<float4> t, SamplerState s, float2 uv, float bias)
{
   return DecodeNormalMap(t.SampleBias(s, uv, bias).xy);
}
float3 SampleNormalMapBiasWithStrength(Texture2D<float4> t, SamplerState s, float2 uv, float bias, float3 strength)
{
   float3 n = SampleNormalMapBias(t, s, uv, bias);
   return normalize(float3(n.xy * strength.xy, n.z));
}
float3 SampleNormalMapArray(Texture2DArray<float4> t, SamplerState s, float slice, float2 uv)
{
   return DecodeNormalMap(t.Sample(s, float3(uv, slice)).xy);
}
#endif
