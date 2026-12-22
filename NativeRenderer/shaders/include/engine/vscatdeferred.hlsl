// Volumetric fog, step 3: the lit picture seen through the volume. SCENE_MASK: tiles wholly covered are left out.
#include "Engine.hlsl"
Texture3D gAccumScatteringTex : register(t0);
Texture2D gSrcLightAccumBuffer : register(t1);
Texture2D gLinearDepthTex : register(t2);
#if SCENE_MASK
Texture2D gSceneMask : register(t3);
#endif
SamplerState gAccumScatteringTexSampler : register(s0);
RWTexture2D<float4> gDstLightAccumBuffer : register(u100);
cbuffer Camera : register(b2)
{
   float4 gCameraNearFarParams;
};
cbuffer RndCShaderVScatDeferred : register(b8)
{
   float4 gDimensions : packoffset(c0); // zw: a pixel's size
   float2 gDepthFracOffsetParams : packoffset(c5);
   float gFogEndDistance : packoffset(c6);
   float gFogDensity : packoffset(c7);
   float3 gTexelSize : packoffset(c8);
};
float4 Volume(float3 at)
{
   return gAccumScatteringTex.SampleLevel(gAccumScatteringTexSampler, at, 0.0f);
}
[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   uint2 p = id.xy;
#if SCENE_MASK
   if (1.0f <= gSceneMask.Load(int3(p >> 5, 0)).x)
      return;
#endif
   float3 color = gSrcLightAccumBuffer.Load(int3(p, 0)).rgb;
   float depth = gCameraNearFarParams.y * gLinearDepthTex.Load(int3(p, 0)).x;
   float w = gDepthFracOffsetParams.x * depth + gDepthFracOffsetParams.y;
   if (w >= 0.0f)
   {
      float2 uv = float2(p) * gDimensions.zw;
      uv.y = 1.0f - uv.y;
      float2 o = gTexelSize.xy;
      float4 fog = 0.2f * (Volume(float3(uv, w)) + Volume(float3(uv + float2(-o.x, o.y), w)) + Volume(float3(uv + o, w)) +
                           Volume(float3(uv - o, w)) + Volume(float3(uv + float2(o.x, -o.y), w)));
      // Beyond the volume the fog goes on at its plain density.
      color = color * fog.w * exp2(-1.44269504f * gFogDensity * max(0.0f, depth - gFogEndDistance)) + fog.rgb;
   }
   gDstLightAccumBuffer[p] = float4(color, 1.0f);
}
