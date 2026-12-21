// RB4Recomp's own TiledFwdLightingUtl.hlsl (see Common.hlsl): forward lighting of transparent and forward-lit
// pixels from the tiled light lists the lighting compute passes build (32x32 tiles, 8 depth slices).
// shortcut: the light records and the lighting itself are provisional until M2 reads the buffers' layouts and M3
// compares the result with the game's frames; for now, directional lights and the ambient term.
#ifndef RB4_TILED_FWD_LIGHTING_UTL_HLSL
#define RB4_TILED_FWD_LIGHTING_UTL_HLSL
#include "Common.hlsl"
#include "MaterialParams.hlsl"
#include "LightingModelStandard.hlsl"

struct Uint2As32
{
   uint value;
};

struct CSLightIdRange
{
   uint first;
   uint count;
};

struct CSLightPoint
{
   float4 camspacePosRadius;
   float4 color;
};

struct CSLightSpot
{
   float4 camspacePosRadius;
   float4 camspaceDirCosAngle;
   float4 color;
};

struct CSLightDirectional
{
   float4 camspaceDir;
   float4 color;
};

struct CSLightProbe
{
   float4 camspacePosRadius;
   float4 params;
};

struct TiledFwdLightingParams
{
   float2 screenUV;
   float4 targetDimensions;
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
      radiance += CalcStandardLighting(m, n, v, -light.camspaceDir.xyz) * light.color.rgb;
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
