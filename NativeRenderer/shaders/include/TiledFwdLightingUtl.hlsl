// RB4Recomp's own TiledFwdLightingUtl.hlsl (see Common.hlsl): forward lighting of transparent and forward-lit
// pixels from the tiled light lists the lighting compute passes build (32x32 tiles, 8 depth slices).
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
   Texture2DArray<float4> functionTable;  // a 1D table, drawn as 2D (Common.hlsl)
   SamplerState functionTableSampler;
};

// The lighting itself is TiledFwdLightingImpl.hlsl's, included before the pixel program's function, where the
// material has declared the light lists and lighting textures. The sources gather those in locals (BRDFTextures,
// TiledLightingBuffers) that SPIR-V cannot hold (structs of textures and buffers): compile_materials.py and RB4.exe
// drop the locals and their assignments, and the lighting reads the globals.
#define CalcTiledFwdLightingOpaque(params, material, brdf, buffers) Rb4TiledFwdLightingOpaque(params, material)
#define CalcTiledFwdLightingTransparent(params, material, brdf, buffers) Rb4TiledFwdLightingTransparent(params, material)
#endif
