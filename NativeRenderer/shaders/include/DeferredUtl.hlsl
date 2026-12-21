// RB4Recomp's own DeferredUtl.hlsl (see Common.hlsl): the G-buffer a deferred material writes. Targets as in
// the frame dumps: color (RGBA8 sRGB), pixel normals and vertex normals (A2B10G10R10).
// shortcut: the packing is provisional until M3 compares it with the game's G-buffer.
#ifndef RB4_DEFERRED_UTL_HLSL
#define RB4_DEFERRED_UTL_HLSL
#include "Common.hlsl"
#include "MaterialParams.hlsl"

void DeferredWriteGBufferNormal(float3 camspacePixelNormal, out float4 gbuffer)
{
   gbuffer = float4(camspacePixelNormal * 0.5f + 0.5f, 0.0f);
}

void DeferredWriteToGBuffer(MaterialParams p, float3 camspacePixelNormal, float3 camspaceVertexNormal,
                            out float4 color0, out float4 gbuffer1, out float4 gbuffer2)
{
   color0 = float4(p.color, p.metallicity);
   gbuffer1 = float4(camspacePixelNormal * 0.5f + 0.5f, p.smoothness);
   gbuffer2 = float4(camspaceVertexNormal * 0.5f + 0.5f, p.lightingPath == HX_LIGHTING_PATH_DEFERRED_EMISSIVE ? 1.0f : 0.0f);
}
#endif
