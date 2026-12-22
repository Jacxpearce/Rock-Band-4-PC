// A smaller copy. TAPS: 1, or 4 around the pixel. BRIGHT_PASS: of what is brighter than 1, by how much it is (its
// luminance, or with BY_VALUE its brightest channel).
#include "Engine.hlsl"
Texture2D gTexture : register(t0);
SamplerState gTexSampler : register(s0);
#if TAPS == 4
cbuffer RndShaderDownsample : register(b8)
{
   float4 gTexelOffset;
};
#endif
float4 Tap(float2 uv)
{
   float4 c = gTexture.Sample(gTexSampler, uv);
#if BRIGHT_PASS
#if BY_VALUE
   float brightness = max(c.r, max(c.g, c.b));
#else
   float brightness = Luminance(c.rgb);
#endif
   c.rgb = max(c.rgb * (brightness - 1.0f), 0.0f);
#endif
   return c;
}
float4 pshader(FullscreenInput i) : SV_Target0
{
   CLIP(i)
#if TAPS == 4
   float2 o = 2.0f * gTexelOffset.xy;
   return 0.25f * (Tap(i.uv - o) + Tap(i.uv + o) + Tap(i.uv + float2(o.x, -o.y)) + Tap(i.uv + float2(-o.x, o.y)));
#else
   return Tap(i.uv);
#endif
}
