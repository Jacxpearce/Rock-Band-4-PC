// Fog over the lit picture: the sky's color, by a falloff of the depth (alpha). None where nothing was drawn.
#include "Engine.hlsl"
Texture2D gSkyTex : register(t0);
Texture2D gLinearDepthMap : register(t1);
Texture2DArray gFunctionTable : register(t2); // 1D array: ours are 2D, one row high
SamplerState gSkyTexSampler : register(s0);
SamplerState gLinearDepthMapSampler : register(s1);
SamplerState gFunctionTableSampler : register(s2);
cbuffer Camera : register(b2)
{
   float4 gCameraNearFarParams;
};
cbuffer RndShaderFogDeferred : register(b8)
{
   float3 gFalloffParams; // scale, offset, the function table's row
};
float4 pshader(FullscreenInput i) : SV_Target0
{
   CLIP(i)
   float3 sky = gSkyTex.Sample(gSkyTexSampler, i.uv).rgb;
   float depth = saturate(gLinearDepthMap.Sample(gLinearDepthMapSampler, i.uv).x);
   float clear = gFunctionTable.Sample(gFunctionTableSampler,
                                       float3(gCameraNearFarParams.y * gFalloffParams.x * depth + gFalloffParams.y, 0.0f,
                                              trunc(gFalloffParams.z))).x;
   return float4(sky, 1.0f - (depth != 1.0f ? clear : 0.0f));
}
