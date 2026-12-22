// The scene mask, less every pixel next to one outside it.
#include "Engine.hlsl"
Texture2D gUnrefinedMask : register(t0);
cbuffer RenderTarget : register(b1)
{
   float2 gTargetDimensions;
};
bool Masked(int2 p)
{
   return any(p < 0) || any(p >= int2(gTargetDimensions)) || gUnrefinedMask.Load(int3(p, 0)).x >= 1.0f;
}
float4 pshader(FullscreenInput i) : SV_Target0
{
   CLIP(i)
   int2 p = int2(gTargetDimensions * i.uv);
   bool all4 = Masked(p + int2(-1, 0)) && Masked(p + int2(1, 0)) && Masked(p + int2(0, -1)) && Masked(p + int2(0, 1));
   return float4(gUnrefinedMask.Load(int3(p, 0)).x >= 1.0f && all4 ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
}
