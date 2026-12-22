// FXAA (Timothy Lottes' first, console version): where the four half-pixel corners around a pixel differ enough, the
// average of two or four taps along the edge.
#include "Engine.hlsl"
cbuffer RndShaderFXAA : register(b8)
{
   float2 gTargetDimensionsRcp;
};
#if HX_PROGRAM_TYPE == 1
struct Input
{
   [[vk::location(0)]] float3 position : POSITION;
   [[vk::location(5)]] float2 uv : TEXCOORD0;
   [[vk::location(8)]] float4 row0 : TEXCOORD8;
   [[vk::location(9)]] float4 row1 : TEXCOORD9;
   [[vk::location(10)]] float4 row2 : TEXCOORD10;
};
struct Output
{
   PARAM(0) float2 uv : TEXCOORD0;
   PARAM(1) float4 corners : TEXCOORD1;
   float4 position : SV_Position;
};
Output vshader(Input i)
{
   Output o;
   float4 p = float4(i.position, 1.0f);
   o.uv = i.uv;
   o.corners = float4(i.uv - 0.5f * gTargetDimensionsRcp, i.uv + 0.5f * gTargetDimensionsRcp);
   o.position = float4(dot(i.row0, p), dot(i.row1, p), dot(i.row2, p), 1.0f);
   return o;
}
#else
Texture2D gSrcTex : register(t0);
SamplerState gSrcTexSampler : register(s0);
struct PixelInput
{
   CLIP_INPUT
   PARAM(0) float2 uv : TEXCOORD0;
   PARAM(1) float4 corners : TEXCOORD1;
};
float4 At(float2 uv) { return gSrcTex.SampleLevel(gSrcTexSampler, uv, 0.0f); }
float Luma(float3 c) { return dot(saturate(c), float3(0.2126f, 0.7152f, 0.0722f)); }
float4 pshader(PixelInput i) : SV_Target0
{
   CLIP(i)
   float nw = Luma(At(i.corners.xy).rgb), ne = Luma(At(i.corners.zy).rgb) + 1.0f / 384.0f;
   float sw = Luma(At(i.corners.xw).rgb), se = Luma(At(i.corners.zw).rgb);
   float4 c = At(i.uv);
   float m = Luma(c.rgb);
   float low = min(min(nw, ne), min(sw, se)), high = max(max(nw, ne), max(sw, se));
   if (max(high, m) - min(low, m) >= max(0.05f, 0.125f * high))
   {
      float2 along = float2(sw - ne + (se - nw), sw - ne - (se - nw));
      along = normalize(along);
      float2 far = clamp(along / (8.0f * min(abs(along.x), abs(along.y))), -2.0f, 2.0f) * 2.0f * gTargetDimensionsRcp;
      float2 near = along * 0.5f * gTargetDimensionsRcp;
      float3 two = At(i.uv + near).rgb + At(i.uv - near).rgb;
      float3 four = 0.25f * (two + At(i.uv + far).rgb + At(i.uv - far).rgb);
      float l = Luma(four);
      c.rgb = l < low || l > high ? 0.5f * two : four;
   }
   return float4(saturate(c.rgb), c.a);
}
#endif
