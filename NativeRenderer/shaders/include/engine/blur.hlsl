// One direction of a blur, SAMPLES weighted taps. ARRAY: of one layer of an array. SCENE_MASK: 0 in tiles wholly
// covered. DEPTH_AWARE: of x, among taps whose depth (y) is close, z scales the taps' distance (the ambient occlusion
// and soft shadows). AXIS (0 across, 1 down): and a pixel whose tiles hold one kind only (the classification: above
// 0.5) is copied.
#include "Engine.hlsl"
#if ARRAY
Texture2DArray gTexArray : register(t1);
SamplerState gTexArraySampler : register(s1);
#define TAP(at) gTexArray.SampleLevel(gTexArraySampler, float3(at, trunc(gArraySlice)), 0.0f)
#else
#define TAP(at) gTexture.SampleLevel(gTexSampler, at, 0.0f)
SamplerState gTexSampler : register(s0);
#endif
#if !ARRAY || defined(AXIS)
Texture2D gTexture : register(t0);
#endif
#if SCENE_MASK
Texture2D gSceneMask : register(t2);
#endif
cbuffer RndShaderBlur : register(b8)
{
   float gArraySlice : packoffset(c0);
   float4 gBlurSampleOffsetsWeights[32] : packoffset(c1); // xy offset, z weight
   float4 gMaxOffset : packoffset(c33);
   float3 gTileInfo : packoffset(c34);
};
#if SCENE_MASK || defined(AXIS)
cbuffer RenderTarget : register(b1)
{
   float2 gTargetDimensions;
};
#endif
#ifdef AXIS
Texture2D gTiledClassificationBuffer : register(t3);
// Whether every tile the taps can reach is of the pixel's own kind, one that needs no blur.
bool OneKind(uint2 pixel)
{
   uint tile = uint(int(gTileInfo.z));
#if AXIS == 0
   int reach = int(gMaxOffset.z), at = int(pixel.x), size = int(gTargetDimensions.x);
#else
   int reach = int(gMaxOffset.w), at = int(pixel.y), size = int(gTargetDimensions.y);
#endif
   uint2 t = pixel / tile;
   uint first = uint(max(0, at - reach)) / tile, last = uint(min(at + reach, size - 1)) / tile;
   float here = gTiledClassificationBuffer.Load(int3(t, 0)).x;
   bool one = here > 0.5f;
   for (uint n = first; n <= last; ++n)
   {
#if AXIS == 0
      float other = gTiledClassificationBuffer.Load(int3(n, t.y, 0)).x;
#else
      float other = gTiledClassificationBuffer.Load(int3(t.x, n, 0)).x;
#endif
      if (other != 0.0f && other != here)
         one = false;
   }
   return one;
}
#endif
float4 pshader(FullscreenInput i) : SV_Target0
{
   CLIP(i)
#if SCENE_MASK || defined(AXIS)
   uint2 pixel = uint2(gTargetDimensions * i.uv);
#endif
#if SCENE_MASK
   if (gSceneMask.Load(int3(pixel >> 5, 0)).x >= 1.0f)
      return 0.0f;
#endif
#ifdef AXIS
   if (OneKind(pixel))
      return gTexture.Load(int3(pixel, 0));
#endif
   int k;
#if DEPTH_AWARE
   float3 c = TAP(i.uv).xyz;
   float scale = c.z != 0.0f ? c.z : 1.0f;
   float sum = 0.0f, weights = 0.0f;
   for (k = 0; k < SAMPLES; ++k)
   {
      float3 o = gBlurSampleOffsetsWeights[k].xyz;
      float2 s = TAP(i.uv + o.xy * scale).xy;
      float w = abs(s.y - c.y) > 0.1f ? 0.0f : o.z;
      sum += w * s.x;
      weights += w;
   }
   return float4(weights == 0.0f ? c.x : sum / weights, c.y, c.z, 0.0f);
#else
   float4 total = 0.0f;
   for (k = 0; k < SAMPLES; ++k)
   {
      float3 o = gBlurSampleOffsetsWeights[k].xyz;
      total += o.z * TAP(i.uv + o.xy);
   }
   return total;
#endif
}
