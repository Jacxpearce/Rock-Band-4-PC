// A movie's planes to linear RGB. ALPHA_PLANE: with its own alpha.
#include "Engine.hlsl"
Texture2D gYPlane : register(t0);
Texture2D gCRPlane : register(t1);
Texture2D gCBPlane : register(t2);
#if ALPHA_PLANE
Texture2D gAPlane : register(t3);
SamplerState gAPlaneSampler : register(s3);
#endif
SamplerState gYPlaneSampler : register(s0);
SamplerState gCRPlaneSampler : register(s1);
SamplerState gCBPlaneSampler : register(s2);
cbuffer RndShaderBinkConvert : register(b8)
{
   float4 gYScale;
   float4 gCRScale;
   float4 gCBScale;
   float4 gFullScale;
   float4 gFullOffset;
};
float4 pshader(FullscreenInput i) : SV_Target0
{
   CLIP(i)
   float4 c = gFullOffset + gYScale * gYPlane.Sample(gYPlaneSampler, i.uv).x +
              gCRScale * gCRPlane.Sample(gCRPlaneSampler, i.uv).x + gCBScale * gCBPlane.Sample(gCBPlaneSampler, i.uv).x;
#if ALPHA_PLANE
   c.a = gAPlane.Sample(gAPlaneSampler, i.uv).x;
#endif
   return float4(pow(max(c.rgb, 0.0f), 2.2f), c.a);
}
