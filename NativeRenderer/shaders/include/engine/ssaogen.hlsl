// Ambient occlusion: three directions at random for each pixel, two steps along each.
#include "Engine.hlsl"
Texture2D gLinearDepthBuffer : register(t0);
Texture2D gGBufferNormal : register(t1);
Texture2D gNoiseTex : register(t2);
Texture2D gSceneMask : register(t3);
RWTexture2D<float4> gOutputBuffer : register(u100);
cbuffer Camera : register(b2)
{
   float4 gCameraNearFarParams;
   float4 gCameraMiscParams;
   float4 gCameraViewExtents[4]; // the view's corners (xy near, zw far): top left, right, bottom
};
cbuffer RndCShaderSSAOGen : register(b8)
{
   float4 gDimensions; // zw: a pixel's size
   float4 gParams;     // the reach's scale, the farthest an occluder counts, the angle's bias, the result's exponent
};
float3 ViewPosition(float2 pixel, float depth)
{
   float2 uv = gDimensions.zw * pixel;
   float4 e = lerp(lerp(gCameraViewExtents[0], gCameraViewExtents[1], uv.x),
                   lerp(gCameraViewExtents[2], gCameraViewExtents[3], uv.x), uv.y);
   float2 xz = lerp(e.xy, e.zw, depth);
   return float3(xz.x, gCameraNearFarParams.y * depth, xz.y);
}
float Occlusion(float2 at, float3 position, float3 normal, inout float horizon)
{
   at = trunc(at);
   float3 v = ViewPosition(at, gLinearDepthBuffer.Load(int3(int2(at), 0)).x) - position;
   float distance = length(v);
   float angle = dot(normal, v) / max(distance, 0.0001f);
   float share = saturate(distance / gParams.y);
   float result = max(angle - horizon, 0.0f) * saturate(1.0f - share * share);
   horizon = max(horizon, angle);
   return result;
}
[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   uint2 size;
   gLinearDepthBuffer.GetDimensions(size.x, size.y);
   if (any(id.xy >= size))
      return;
   float result = 1.0f;
#if !NO_OCCLUSION // rb4_ambient_occlusion = "off"
   if (gSceneMask.Load(int3(id.xy >> 5, 0)).x < 1.0f)
   {
      float depth = gLinearDepthBuffer.Load(int3(id.xy, 0)).x;
      float4 noise = gNoiseTex.Load(int3(id.xy & 255, 0));
      float4 packed = gGBufferNormal.Load(int3(id.xy, 0)) * 2.0f - 1.0f;
      float3 normal = float3(packed.x, sqrt(saturate(1.0f - dot(packed.xy, packed.xy))) * packed.w, packed.y);
      float2 pixel = float2(id.xy);
      float3 position = ViewPosition(pixel, depth);
      float reach = 0.5f * gParams.x * (25.0f - 15.0f * depth);
      float2 a = reach * normalize(noise.xy), b = reach * normalize(noise.zw) * float2(1.0f, -1.0f);
      float2 steps[3] = {a, -a, b};
      float sum = 0.0f;
      for (int i = 0; i < 3; ++i)
      {
         float horizon = gParams.z;
         sum += Occlusion(pixel + steps[i], position, normal, horizon);
         sum += Occlusion(pixel + steps[i] * 2.0f, position, normal, horizon);
      }
      result = pow(saturate(1.0f - sum / 3.0f), gParams.w);
   }
#endif
   gOutputBuffer[id.xy] = result;
}
