// The depth buffer as a share of the far distance. A thread does 2x2 pixels. ORTHOGRAPHIC: from such a camera's.
#include "Engine.hlsl"
Texture2D gDepth : register(t0);
RWTexture2D<float4> gLinearDepth : register(u100);
cbuffer Camera : register(b2)
{
   float4 gCameraNearFarParams;
   float4 gCameraMiscParams; // zw: the depth range's scale and offset
};
cbuffer RndCShaderLinearizeDepth : register(b8)
{
   float2 gDimensions;
};
[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   uint2 last = uint2(gDimensions) - 1;
   for (uint i = 0; i < 4; ++i)
   {
      uint2 p = min(last, id.xy * 2 + uint2(i & 1, i >> 1));
      float depth = gCameraMiscParams.w + gCameraMiscParams.z * gDepth.Load(int3(p, 0)).x;
#if ORTHOGRAPHIC
      gLinearDepth[p] = 1.0f - gCameraNearFarParams.w / gCameraNearFarParams.y * depth;
#else
      gLinearDepth[p] = gCameraNearFarParams.x / (gCameraNearFarParams.x + gCameraNearFarParams.w * depth);
#endif
   }
}
