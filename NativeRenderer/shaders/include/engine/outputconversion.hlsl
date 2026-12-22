// The frame's range raised to start at the display's minimum.
#include "Engine.hlsl"
Texture2D gSrcTex : register(t0);
SamplerState gSrcTexSampler : register(s0);
cbuffer RndShaderOutputConversion : register(b8)
{
   float gMinIntensity;
};
float4 pshader(FullscreenInput i) : SV_Target0
{
   CLIP(i)
   float4 c = gSrcTex.Sample(gSrcTexSampler, i.uv);
   return float4((1.0f - gMinIntensity) * c.rgb + gMinIntensity, c.a);
}
