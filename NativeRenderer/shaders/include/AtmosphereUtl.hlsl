// RB4Recomp's own AtmosphereUtl.hlsl (see Common.hlsl): fog and volumetric scattering on forward-shaded pixels.
// shortcut: behaviour provisional (fog from a screen-space fog texture; scattering from a froxel volume) until
// checked against the frame dumps in M3.
#ifndef RB4_ATMOSPHERE_UTL_HLSL
#define RB4_ATMOSPHERE_UTL_HLSL
#include "Common.hlsl"

// The fog's color (rgb) and amount (a) at this pixel, blended over its color.
float3 CalcFogFwdShaded(Texture2D<float4> fogTex, SamplerState fogSampler, Texture1DArray<float4> functionTable,
                        SamplerState functionSampler, float2 screenUV, uint slice, float3 color, float camspaceDepth,
                        float3 fogParams)
{
   float4 fog = fogTex.SampleLevel(fogSampler, screenUV, 0.0f);
   float amount = saturate(fog.a * saturate((camspaceDepth - fogParams.x) * fogParams.y));
   return lerp(color, fog.rgb, amount);
}

// The scattering volume holds in-scattered light (rgb) and transmittance (a), by screen position and depth.
float3 ApplyVolumetricScatteringFwdShaded(Texture3D<float4> volume, SamplerState s, float3 color, float2 screenUV,
                                          float camspaceDepth, float3 params0, float2 params1, float4 blendParams)
{
   float w = saturate(log2(max(camspaceDepth * params0.x + params0.y, 1e-6f)) * params0.z);
   float4 scattering = volume.SampleLevel(s, float3(screenUV, w), 0.0f);
   return lerp(color, color * scattering.a + scattering.rgb, saturate(blendParams.x));
}
#endif
