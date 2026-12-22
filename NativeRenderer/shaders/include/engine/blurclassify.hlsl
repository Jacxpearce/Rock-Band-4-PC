// What each tile that needs a blur holds: 1 pixels with a value (x), 0.667 without, 0.333 both. A tile that needs none
// (0 in the source) keeps its mark.
#include "Engine.hlsl"
Texture2D gSrcBuffer : register(t0);
Texture2D gSrcClassificationBuffer : register(t1);
RWTexture2D<float4> gDstClassificationBuffer : register(u100);
cbuffer RndCShaderBlurClassify : register(b8)
{
   float2 gDimensions;
   float3 gTileParams; // z: the tiles' size
};
groupshared uint sEmpty;
groupshared uint sFilled;
[numthreads(8, 8, 1)]
void cshader(uint3 group : SV_GroupID, uint3 id : SV_GroupThreadID, uint index : SV_GroupIndex)
{
   if (index == 0)
   {
      sEmpty = 0;
      sFilled = 0;
   }
   GroupMemoryBarrierWithGroupSync();
   float4 mark = gSrcClassificationBuffer.Load(int3(group.xy, 0));
   if (mark.x == 0.0f)
   {
      if (index == 0)
         gDstClassificationBuffer[group.xy] = mark;
      return;
   }
   uint tile = uint(gTileParams.z), steps = tile >> 3;
   uint2 size = uint2(gDimensions);
   for (uint y = 0; y < steps; ++y)
      for (uint x = 0; x < steps; ++x)
      {
         uint2 p = group.xy * tile + id.xy + 8 * uint2(x, y);
         if (all(p < size))
         {
            float2 c = gSrcBuffer.Load(int3(p, 0)).xw;
            if (c.y > 0.0f)
            {
               if (c.x != 0.0f)
                  InterlockedOr(sFilled, 1u);
               else
                  InterlockedOr(sEmpty, 1u);
            }
         }
      }
   GroupMemoryBarrierWithGroupSync();
   if (index == 0)
   {
      float result = sFilled != 0 ? (sEmpty != 0 ? 0.333f : 1.0f) : (sEmpty != 0 ? 0.667f : 0.0f);
      gDstClassificationBuffer[group.xy] = float4(result, 0.0f, 0.0f, 0.0f);
   }
}
