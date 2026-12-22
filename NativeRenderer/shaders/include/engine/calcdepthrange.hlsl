// The nearest and farthest depth of each 32x32 tile.
#include "Engine.hlsl"
Texture2D gLinearDepthBuffer : register(t0);
RWTexture2D<float4> gTiledDepthRangeBuffer : register(u100);
groupshared float2 sRange[64];
[numthreads(8, 8, 1)]
void cshader(uint3 group : SV_GroupID, uint3 id : SV_GroupThreadID, uint index : SV_GroupIndex)
{
   uint2 size;
   gLinearDepthBuffer.GetDimensions(size.x, size.y);
   float2 range = float2(1.0f, 0.0f);
   for (uint i = 0; i < 16; ++i)
   {
      uint2 p = group.xy * 32 + id.xy + 8 * uint2(i & 3, i >> 2);
      if (all(p < size))
      {
         float depth = gLinearDepthBuffer.Load(int3(p, 0)).x;
         range = float2(min(range.x, depth), max(range.y, depth));
      }
   }
   sRange[index] = range;
   GroupMemoryBarrierWithGroupSync();
   if (index == 0)
   {
      for (uint k = 1; k < 64; ++k)
         range = float2(min(range.x, sRange[k].x), max(range.y, sRange[k].y));
      gTiledDepthRangeBuffer[group.xy] = float4(range, 0.0f, 0.0f);
   }
}
