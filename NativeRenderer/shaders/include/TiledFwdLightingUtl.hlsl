// RB4Recomp's own TiledFwdLightingUtl.hlsl (see Common.hlsl): forward lighting of transparent and forward-lit
// pixels from the tiled light lists the lighting compute passes build (32x32 tiles, 8 depth slices).
// shortcut: the light records and the lighting itself are provisional until M2 reads the buffers' layouts and M3
// compares the result with the game's frames; for now, directional lights and the ambient term.
#ifndef RB4_TILED_FWD_LIGHTING_UTL_HLSL
#define RB4_TILED_FWD_LIGHTING_UTL_HLSL
#include "Common.hlsl"
#include "MaterialParams.hlsl"
#include "LightingModelStandard.hlsl"

// The light records (the structured buffers' elements), as the compiled shaders' reflection lays them out.
struct Uint2As32
{
   uint data;
};

struct CSLightIdRange
{
   uint numLights[4];
   uint numProbes;
   uint startIndex;
   float2 _pad1;
};

struct CSPlane
{
   float a;
   float b;
   float c;
   float d;
};

struct CSSphere
{
   float3 center;
   float radius;
};

struct CSLightPoint
{
   float3 color;
   int isVolumetric;
   float3 falloffParams;
   int illumType;
   float2 lightWrapParams;
   int cookieIndex;
   int shadowMapIndex;
   float3 posCamSpace;
   uint environBits;
   row_major float3x4 camToLightXfm;
   row_major float3x4 worldToLightXfm;
   CSPlane clipPlaneCamSpace;
   float bulbRadius;
   float _pad1;
   float _pad2;
   float _pad3;
   CSSphere worldSphere;
};

struct CSLightSpot
{
   float3 color;
   int isVolumetric;
   float3 angleFalloffParams;
   int illumType;
   float3 posCamSpace;
   uint environBits;
   float2 lightWrapParams;
   float2 sphereDepthRange;
   float4 distanceFalloffParams;
   row_major float3x4 camToLightXfm;
   row_major float3x4 worldToLightXfm;
   CSPlane clipPlaneCamSpace;
   float4 cookieParams;
   int cookieIndex;
   int shadowDepthMapIndex;
   int shadowMapIndex;
   int shadowCastContext;
   float4 shadowParams;
   float4 shadowNearFarParams;
   float bulbRadius;
   float _pad1;
   float _pad2;
   float _pad3;
   CSSphere worldSphere;
   float3 worldConeAxis;
   float _pad4;
   float3 worldConeTopCenter;
   float worldConeTopRadius;
   float3 worldConeBotCenter;
   float worldConeBotRadius;
   CSSphere worldRoundedConeSphere;
};

struct CSLightDirectional
{
   float3 color;
   int isVolumetric;
   float3 directionCamSpace;
   int illumType;
   float2 lightWrapParams;
   uint environBits;
   float _pad1;
   float2 cookieScale;
   int cookieIndex;
   float _pad2;
   row_major float3x4 camToLightXfm;
};

struct CSLightProbe
{
   uint indexA;
   uint indexB;
   float blendAmount;
   float _pad1;
   float3 falloffParams;
   float _pad2;
   row_major float3x4 camToLightXfm;
   CSSphere worldSphere;
};

struct TiledFwdLightingParams
{
   float2 screenUV;
   float2 targetDimensions;
   uint tileSize;
   uint numTileDepthSlices;
   uint2 tileCounts;
   uint numDirectionalLights;
   int environIndex;
   float3 camspacePos;
   float3 camspaceNormal;
   float3 camspaceVertexBitangent;
   float4 lightingModelExtra0;
   float4 lightingModelExtra1;
   float4 lightingModelExtra2;
};

struct BRDFTextures
{
   Texture2D<float4> lightingModelExtraTex0;
   SamplerState lightingModelExtraSampler0;
   Texture2D<float4> lightingModelExtraTex1;
   SamplerState lightingModelExtraSampler1;
   Texture1DArray<float4> functionTable;
   SamplerState functionTableSampler;
};

// The light lists and lighting textures: the sources gather them in a local TiledLightingBuffers, which SPIR-V
// cannot hold (a struct of buffers), so compile_materials.py drops that local and its assignments, and the
// lighting reads the material's own globals (gDirectionalLights, gAmbientOcclusion...) at the call.
float3 CalcTiledFwdLightingFromBuffers(TiledFwdLightingParams p, MaterialParams m,
                                       StructuredBuffer<CSLightDirectional> directionalLights,
                                       Texture2D<float4> ambientOcclusion, SamplerState ambientOcclusionSampler)
{
   float3 n = normalize(p.camspaceNormal);
   float3 v = normalize(-p.camspacePos);
   float3 radiance = 0.0f;
   for (uint i = 0; i < p.numDirectionalLights; ++i)
   {
      CSLightDirectional light = directionalLights[i];
      radiance += CalcStandardLighting(m, n, v, -light.directionCamSpace) * light.color;
   }
   float ao = ambientOcclusion.SampleLevel(ambientOcclusionSampler, p.screenUV, 0.0f).r;
   radiance += m.color * ao * 0.03f + m.emissive;
   return radiance;
}

#define CalcTiledFwdLightingOpaque(params, material, brdf, buffers) \
   CalcTiledFwdLightingFromBuffers(params, material, gDirectionalLights, gAmbientOcclusion, gSeparateSampler_Clamp_Bilinear)
#define CalcTiledFwdLightingTransparent(params, material, brdf, buffers) \
   CalcTiledFwdLightingFromBuffers(params, material, gDirectionalLights, gAmbientOcclusion, gSeparateSampler_Clamp_Bilinear)
#endif
