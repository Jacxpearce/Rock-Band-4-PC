// RB4Recomp's own AtmosphereUtl.hlsl (see Common.hlsl): fog and volumetric scattering on forward-shaded pixels, as
// the PS4 programs do them (unlit's StandardFog and StandardVScat programs, gem's FwdLitOpaque program).
#ifndef RB4_ATMOSPHERE_UTL_HLSL
#define RB4_ATMOSPHERE_UTL_HLSL
#include "Common.hlsl"

// Both are macros over a function of the sampled values, as in Common.hlsl's sampling: no texture or sampler argument.

// The fog texture's color (screen space) where the fog curve (a row of the function table, by depth) is 0, the
// pixel's own color where it is 1.
float3 Rb4BlendFog(float3 fog, float3 color, float amount)
{
   return fog + (color - fog) * amount;
}
#define CalcFogFwdShaded(fogTex, fogSampler, functionTable, functionSampler, screenUV, slice, color, camspaceDepth, \
                         fogParams) \
   Rb4BlendFog((fogTex).Sample((fogSampler), (screenUV)).rgb, (color), \
               SampleTextureArray1D((functionTable), (functionSampler), trunc((fogParams).z), \
                                    (fogParams).x * (camspaceDepth) + (fogParams).y).x)

// The scattering volume (screen x, 1 - screen y, depth slice) holds in-scattered light (rgb) and transmittance (a);
// params0: on (x), the depth slice's scale and offset (y, z); params1: the start and density of the extra
// extinction (x, y); blendParams: a color (rgb) the pixel blends toward instead of the in-scattered light, by w.
float3 Rb4ApplyScattering(float4 scattering, float3 color, float camspaceDepth, float3 params0, float2 params1,
                          float4 blendParams)
{
   float w = params0.y * camspaceDepth + params0.z;
   if (!(params0.x != 0.0f && w >= 0.0f))
   {
      return color;
   }
   float t = scattering.a * exp2(-1.44269504f * (params1.y * max(0.0f, camspaceDepth - params1.x)));
   float3 scattered = color * t + scattering.rgb;
   float3 blended = (color * t + blendParams.rgb) - blendParams.rgb * t;
   return scattered + blendParams.w * (blended - scattered);
}
#define ApplyVolumetricScatteringFwdShaded(volume, s, color, screenUV, camspaceDepth, params0, params1, blendParams) \
   Rb4ApplyScattering((volume).Sample((s), float3((screenUV).x, 1.0f - (screenUV).y, \
                                                  (params0).y * (camspaceDepth) + (params0).z)), \
                      (color), (camspaceDepth), (params0), (params1), (blendParams))
#endif
