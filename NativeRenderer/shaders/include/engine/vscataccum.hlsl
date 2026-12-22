// Volumetric fog, step 2: from the eye outward, the light gathered up to each cell of the volume (rgb) and how much of
// what is behind it still shows (w). Stops past the farthest pixel of the tiles around. SCENE_MASK: nothing where
// those tiles are wholly covered.
#include "Engine.hlsl"
Texture3D gDensityInscatteringTex : register(t0);
Texture2D gTiledDepthRangeBuffer : register(t1); // y: each tile's farthest depth
#if SCENE_MASK
Texture2D gSceneMask : register(t2);
#endif
RWTexture3D<float4> gOutputTex : register(u100);
cbuffer RndCShaderVScatAccumScattering : register(b8)
{
   float3 gSrcDimensions : packoffset(c0);
   float3 gDstDimensions : packoffset(c1);
   float2 gScreenDimensions : packoffset(c2);
   float4 gDepthFracOffsetParams : packoffset(c3);
};
float Transmittance(float density) { return exp2(-1.44269504f * density); }
[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   float2 cell = float2(id.xy);
   float2 low = float2(saturate((cell.x - 1.5f) / gDstDimensions.x), saturate(1.0f - (cell.y + 2.5f) / gDstDimensions.y));
   float2 high = float2(saturate((cell.x + 2.5f) / gDstDimensions.x), saturate(1.0f - (cell.y - 1.5f) / gDstDimensions.y));
   uint2 first = uint2(gScreenDimensions * low) >> 5, last = uint2(gScreenDimensions * high) >> 5;
   float farthest = 0.0f;
#if SCENE_MASK
   bool covered = true;
#endif
   for (uint y = first.y; y <= last.y; ++y)
      for (uint x = first.x; x <= last.x; ++x)
      {
         farthest = max(farthest, gTiledDepthRangeBuffer.Load(int3(x, y, 0)).y);
#if SCENE_MASK
         if (gSceneMask.Load(int3(x, y, 0)).x < 1.0f)
            covered = false;
#endif
      }
#if SCENE_MASK
   if (covered)
      return;
#endif
   uint slices = uint(gDstDimensions.z);
   uint count = min(slices, uint(gDstDimensions.z * (gDepthFracOffsetParams.y + gDepthFracOffsetParams.x * farthest) +
                                 0.5f) + 1);
   float4 sum = gDensityInscatteringTex.Load(int4(id.xy, 0, 0));
   gOutputTex[uint3(id.xy, 0)] = float4(sum.rgb, Transmittance(sum.w));
   for (uint z = 1; z < count; ++z)
   {
      float4 next = gDensityInscatteringTex.Load(int4(id.xy, z, 0));
      sum.rgb += saturate(Transmittance(sum.w)) * next.rgb;
      sum.w += next.w;
      gOutputTex[uint3(id.xy, z)] = float4(sum.rgb, Transmittance(sum.w));
   }
   if (count < slices)
      gOutputTex[uint3(id.xy, count)] = float4(1.0f, 0.0f, 1.0f, 1.0f); // never seen: the game marks it magenta
}
