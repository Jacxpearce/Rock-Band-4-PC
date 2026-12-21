// RB4Recomp's own Debug.hlsl (see Common.hlsl): the engine's debug views. They are not used in play.
#ifndef RB4_DEBUG_HLSL
#define RB4_DEBUG_HLSL
#include "Common.hlsl"
#include "MaterialParams.hlsl"

cbuffer Debug : register(b6)
{
   float4 gDebugModes;
   float4 gDebugColor;
};

struct DebugVertexParams
{
   float2 uv0;
   float2 uv1;
   float3 normal;
   float3 tangent;
   float3 bitangent;
   float4 color;
};

struct DebugParams
{
   DebugVertexParams vertexParams;
   int debugMode;
   int wouldBeShadingMode;
   int batchId;
   int batchSize;
   float4 debugColor;
   MaterialParams materialParams;
   float3 pixelNormal;
};

bool ShouldDebugModeAlphaCut(int debugMode) { return true; }

void CalcDebugPSColor(DebugParams p, inout float4 color)
{
   color = p.debugColor;
}
#endif
