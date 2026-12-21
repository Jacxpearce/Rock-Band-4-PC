// RB4Recomp's own LightingModelStandard.hlsl (see Common.hlsl): metal/roughness lighting of one light
// (GGX specular, Lambert diffuse). shortcut: provisional until M3 compares it with the game's frames.
#ifndef RB4_LIGHTING_MODEL_STANDARD_HLSL
#define RB4_LIGHTING_MODEL_STANDARD_HLSL
#include "Common.hlsl"
#include "MaterialParams.hlsl"

float3 CalcStandardLighting(MaterialParams m, float3 n, float3 v, float3 l)
{
   float ndotl = saturate(dot(n, l));
   float3 h = normalize(v + l);
   float ndoth = saturate(dot(n, h));
   float ndotv = max(dot(n, v), 1e-4f);
   float roughness = max(1.0f - m.smoothness, 0.04f);
   float a2 = roughness * roughness * roughness * roughness;
   float d = a2 / (kPi * pow(ndoth * ndoth * (a2 - 1.0f) + 1.0f, 2.0f));
   float k = roughness * roughness * 0.5f;
   float g = (ndotl / (ndotl * (1.0f - k) + k)) * (ndotv / (ndotv * (1.0f - k) + k));
   float3 f0 = lerp(m.dielectricSpecularReflectance, m.color, m.metallicity);
   float3 f = f0 + (1.0f - f0) * pow(1.0f - saturate(dot(v, h)), 5.0f);
   float3 specular = d * g * f / max(4.0f * ndotl * ndotv, 1e-4f);
   float3 diffuse = m.color * (1.0f - m.metallicity) / kPi;
   return (diffuse + specular) * ndotl;
}
#endif
