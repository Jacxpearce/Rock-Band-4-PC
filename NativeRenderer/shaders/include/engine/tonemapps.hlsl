// Tonemapping on the luminance. OP 0: Reinhard's, with a white point; 1: a plain exposure; 2: a power; 3: straight up
// to the exposure, a power above it.
#include "Engine.hlsl"
Texture2D gSourceBuffer : register(t0);
SamplerState gSourceBufferSampler : register(s0);
cbuffer RndTonemapShader : register(b8)
{
   float4 gTonemapParams; // the white point; the power; what keeps the two parts of 3 joined
};
float4 pshader(FullscreenInput i) : SV_Target0
{
   CLIP(i)
   float4 c = gSourceBuffer.Sample(gSourceBufferSampler, i.uv);
#if OP == 1
   return float4(c.rgb / gTonemapParams.x, c.a);
#else
   float l = max(Luminance(c.rgb), 0.0001f);
#if OP == 2
   float mapped = pow(l / gTonemapParams.x, gTonemapParams.y);
#elif OP == 3
   float mapped = l / gTonemapParams.x;
   if (l > gTonemapParams.x)
      mapped = pow(abs(mapped - gTonemapParams.z / gTonemapParams.x), gTonemapParams.y) + gTonemapParams.w;
#else
   float mapped = (l + l * l / (gTonemapParams.x * gTonemapParams.x)) / (1.0f + l);
#endif
   return float4(c.rgb * (mapped / l), c.a);
#endif
}
