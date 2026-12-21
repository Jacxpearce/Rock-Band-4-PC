// RB4Recomp's own MaterialParams.hlsl (see Common.hlsl): what a material's pixel program works out, before
// lighting.
#ifndef RB4_MATERIAL_PARAMS_HLSL
#define RB4_MATERIAL_PARAMS_HLSL
#include "Common.hlsl"

struct MaterialParams
{
   float3 color;
   float alpha;
   float alphaThreshold;
   float metallicity;
   float smoothness;
   float3 emissive;
   float dielectricSpecularReflectance;
   float opacity;
   float hairCuticleTilt;
   float hairDiffuseMult;
   int lightingPath;
};

MaterialParams GetDefaultMaterialParams()
{
   MaterialParams p;
   p.color = 1.0f;
   p.alpha = 1.0f;
   p.alphaThreshold = 0.0f;
   p.metallicity = 0.0f;
   p.smoothness = 0.5f;
   p.emissive = 0.0f;
   p.dielectricSpecularReflectance = 0.04f;
   p.opacity = 1.0f;
   p.hairCuticleTilt = 0.0f;
   p.hairDiffuseMult = 1.0f;
   p.lightingPath = HX_LIGHTING_PATH_UNLIT;
   return p;
}

// Smoothness lowered where the normal changes quickly across a pixel (less specular shimmer).
float AdjustSmoothness(float smoothness, float decay, float3 normalDdx, float3 normalDdy)
{
   float variance = dot(normalDdx, normalDdx) + dot(normalDdy, normalDdy);
   return smoothness * saturate(1.0f - variance * decay);
}
#endif
