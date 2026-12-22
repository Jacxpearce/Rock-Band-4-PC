// RB4Recomp's own Debug.hlsl (see Common.hlsl): the engine's debug views. They are not used in play.
#ifndef RB4_DEBUG_HLSL
#define RB4_DEBUG_HLSL
#include "Common.hlsl"
#include "MaterialParams.hlsl"

cbuffer Debug : register(b7)
{
   float2 gDebugModes : packoffset(c0);
   float4 gDebugColor : packoffset(c1);
   float2 gBatchInfo : packoffset(c2);
   float gPreviewNodeIndex : packoffset(c3.x);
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

// The FastCheap mode's shading: a fixed light from the camera's side, as its PS4 programs do it. The engine's debug
// views (DebugMisc) are not written: RB4.exe keeps those programs translated.
// A macro: passing the whole DebugParams would read the Debug buffer, which the PS4's programs do not have.
#if (HX_SHADING_MODE == HX_SHADING_MODE_FAST_CHEAP)
#define CalcDebugPSColor(params, color) \
   (color).rgb *= dot((params).vertexParams.normal, float3(0.1f, -0.3f, 0.9487f)) * 0.5f + 0.5f
#else
#define CalcDebugPSColor(params, color)
#endif
#endif
