// The bloom added to the frame. HALF_SIZE: from two sizes of it. KEEP_HUE: a color too bright for the screen keeps its
// hue, and turns white only as it gets brighter still.
#include "Engine.hlsl"
Texture2D gSrcTex : register(t0);
#if HALF_SIZE
Texture2D gHalfSizeBloomTex : register(t1);
SamplerState gHalfSizeBloomTexSampler : register(s1);
#endif
Texture2D gQtrSizeBloomTex : register(t2);
SamplerState gSrcTexSampler : register(s0);
SamplerState gQtrSizeBloomTexSampler : register(s2);
cbuffer RndShaderBloom : register(b8)
{
   float3 gBloomParams : packoffset(c0); // intensity, exponent, quarter size's share
   float2 gOverbrightParams : packoffset(c1); // how fast to white, how far
};
float4 pshader(FullscreenInput i) : SV_Target0
{
   CLIP(i)
   float4 src = gSrcTex.Sample(gSrcTexSampler, i.uv);
   float3 bloom = gQtrSizeBloomTex.Sample(gQtrSizeBloomTexSampler, i.uv).rgb;
#if HALF_SIZE
   float3 halfSize = gHalfSizeBloomTex.Sample(gHalfSizeBloomTexSampler, i.uv).rgb;
   bloom = halfSize + gBloomParams.z * (bloom - halfSize);
#endif
   bloom = gBloomParams.x * pow(abs(bloom), gBloomParams.y);
#if KEEP_HUE
   float3 c = saturate(src.rgb) + bloom;
   float brightest = max(c.r, max(c.g, c.b));
   float over = max(0.0f, brightest - 1.0f);
   float white = min(gOverbrightParams.y, gOverbrightParams.x * over * over);
   if (brightest > 1.0f)
      c /= brightest;
   return float4(c + white - white * c, src.a);
#else
   return float4(src.rgb + bloom, src.a);
#endif
}
