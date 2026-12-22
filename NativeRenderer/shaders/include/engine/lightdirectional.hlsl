// How much of a directional light reaches each pixel of the screen: x lit or not, from CASCADES shadow maps, the first
// one the pixel is in.
#include "Engine.hlsl"
#if HX_PROGRAM_TYPE == 1
cbuffer Camera : register(b2)
{
   float4 gCameraNearFarParams : packoffset(c0);
   float4 gCameraMiscParams : packoffset(c1);
   float4 gCameraViewExtents[4] : packoffset(c2); // the view's corners (xy near, zw far): top left, right, bottom
};
struct Input
{
   [[vk::location(0)]] float3 position : POSITION;
   [[vk::location(5)]] float2 uv : TEXCOORD0;
};
struct Output
{
   PARAM(0) float2 uv : TEXCOORD0;
   PARAM(1) float4 viewExtents : TEXCOORD1;
   float4 position : SV_Position;
};
Output vshader(Input i)
{
   Output o;
   o.uv = i.uv;
   o.viewExtents = lerp(lerp(gCameraViewExtents[0], gCameraViewExtents[1], i.uv.x),
                        lerp(gCameraViewExtents[2], gCameraViewExtents[3], i.uv.x), i.uv.y);
   o.position = float4(i.position, 1.0f);
   return o;
}
#else
Texture2D gLinearDepth : register(t0);
Texture2DArray gShadowMapArray : register(t1);
SamplerState gLinearDepthSampler : register(s0);
SamplerState gShadowMapArraySampler : register(s1);
cbuffer Camera : register(b2)
{
   float4 gCameraNearFarParams;
};
cbuffer RndShaderLightDirectionalShadowGen : register(b8)
{
   float2 gShadowParams : packoffset(c0); // the first map's layer, the offset
   float4 gShadowInvOrthoYHeights : packoffset(c1);
   float4 gShadowNearFarParams[4] : packoffset(c2);
   row_major float3x4 gCamToShadowXfms[4] : packoffset(c6);
};
struct PixelInput
{
   CLIP_INPUT
   PARAM(0) float2 uv : TEXCOORD0;
   PARAM(1) float4 viewExtents : TEXCOORD1;
};
float4 pshader(PixelInput i) : SV_Target0
{
   CLIP(i)
   float depth = gLinearDepth.Sample(gLinearDepthSampler, i.uv).x;
   float2 xz = lerp(i.viewExtents.xy, i.viewExtents.zw, depth);
   float4 position = float4(xz.x, gCameraNearFarParams.y * depth, xz.y, 1.0f);
   int cascade = 0;
   float3 p;
   float2 at;
   for (;; ++cascade)
   {
      p = mul(gCamToShadowXfms[cascade], position);
      at = p.xz * float2(1.0f, -1.0f) * gShadowInvOrthoYHeights[cascade] + 0.5f;
      if (cascade == CASCADES - 1 || (all(at >= 0.0f) && all(at <= 1.0f)))
         break;
   }
   float stored = gShadowMapArray.SampleLevel(gShadowMapArraySampler, float3(at, float(int(gShadowParams.x) + cascade)), 0.0f).x;
   float4 range = gShadowNearFarParams[cascade];
   return float4(p.y > gShadowParams.y + range.y - range.w * stored ? 0.0f : 1.0f, 0.0f, 0.0f, 0.0f);
}
#endif
