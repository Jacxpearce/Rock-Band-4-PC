// Depth of field: each out of focus pixel is averaged with 16 taps in a disc of its blur's size, those whose own blur
// reaches it. A group does 32x32 pixels and first keeps them, with a border, in shared memory.
#include "Engine.hlsl"
Texture2D gSceneTex : register(t0);
Texture2D gNormalizedDepthTex : register(t1);
Texture2D gSceneMask : register(t2);
Texture2DArray gFunctionTable : register(t3); // 1D: the emulator's views of 1D textures are 2D
SamplerState gFunctionTableSampler : register(s3);
RWTexture2D<float4> gOutputSceneTex : register(u100);
cbuffer RndCShaderDOFDiscBlur : register(b8)
{
   float4 gTextureSize;
   float3 gFalloffParams; // the depth's scale and offset, the falloff's row in the function table
   float2 gBlurParams;    // x: the widest blur, in pixels
   float gOverbrightLuminance;
};
static const int kBorder = 16;
static const int kSide = 64;
groupshared uint2 sPixels[kSide * kSide]; // rgb and the blur's radius, as halves
static const float2 kDisc[16] = {
   float2(-0.613392f, 0.617481f), float2(0.170019f, -0.040254f), float2(-0.299417f, 0.791925f), float2(0.64568f, 0.49321f),
   float2(-0.651784f, 0.717887f), float2(0.421003f, 0.02707f), float2(-0.817194f, -0.271096f), float2(-0.705374f, -0.668203f),
   float2(0.97705f, -0.108615f), float2(0.063326f, 0.142369f), float2(0.203528f, 0.214331f), float2(-0.667531f, 0.32609f),
   float2(-0.098422f, -0.295755f), float2(-0.885922f, 0.215369f), float2(0.566637f, 0.605213f), float2(0.039766f, -0.3961f)};

float4 LoadPixel(int2 p)
{
   p = min(max(p, 0), int2(gTextureSize.xy) - 1);
   float falloff = saturate(1.0f - (gFalloffParams.x * gNormalizedDepthTex.Load(int3(p, 0)).x + gFalloffParams.y));
   float radius = gBlurParams.x *
                  gFunctionTable.SampleLevel(gFunctionTableSampler, float3(falloff, 0.0f, trunc(gFalloffParams.z)), 0.0f).x;
   return float4(gSceneTex.Load(int3(p, 0)).rgb, radius);
}
void Keep(int2 cell, float4 c)
{
   sPixels[(cell.y + kBorder) * kSide + cell.x + kBorder] = uint2(f32tof16(c.x) | f32tof16(c.y) << 16,
                                                                 f32tof16(c.z) | f32tof16(c.w) << 16);
}
[numthreads(32, 32, 1)]
void cshader(uint3 group : SV_GroupID, uint3 thread : SV_GroupThreadID)
{
   bool used = gSceneMask.Load(int3(group.xy, 0)).x < 1.0f;
   int2 id = int2(thread.xy), corner = int2(group.xy) * 32;
   float4 here = 0.0f;
   if (used)
   {
      // The first 2 * reach columns and rows also load the border's.
      int reach = int(min(16.0f, ceil(gBlurParams.x)));
      int2 beside = id + (id < reach ? 0 : 32) - reach;
      bool2 border = id < 2 * reach;
      here = LoadPixel(corner + id);
      Keep(id, here);
      if (border.x)
         Keep(int2(beside.x, id.y), LoadPixel(corner + int2(beside.x, id.y)));
      if (border.y)
         Keep(int2(id.x, beside.y), LoadPixel(corner + int2(id.x, beside.y)));
      if (all(border))
         Keep(beside, LoadPixel(corner + beside));
   }
   GroupMemoryBarrierWithGroupSync();
   if (!used || any(corner + id >= int2(gTextureSize.xy)))
      return;
   float3 color = here.rgb;
   if (here.w >= 0.5f)
   {
      float3 sum = color;
      float count = 1.0f;
      for (int i = 0; i < 16; ++i)
      {
         float2 o = kDisc[i] * here.w;
         float3 tap = color;
         if (max(abs(o.x), abs(o.y)) >= 0.5f)
         {
            int2 cell = int2(float2(id) + 0.5f + o) + kBorder;
            uint2 kept = sPixels[cell.y * kSide + cell.x];
            float radius = f16tof32(kept.y >> 16);
            if (dot(o, o) > radius * radius)
               continue;
            tap = float3(f16tof32(kept.x), f16tof32(kept.x >> 16), f16tof32(kept.y));
         }
         sum += tap;
         count += 1.0f;
      }
      color = sum / count;
   }
   gOutputSceneTex[corner + id] = float4(color, 0.0f);
}
