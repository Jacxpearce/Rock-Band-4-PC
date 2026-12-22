// RB4Recomp's own DeferredUtl.hlsl (see Common.hlsl): the G-buffer a deferred material writes. Targets as in
// the frame dumps: color (RGBA8 sRGB), pixel normals and vertex normals (A2B10G10R10). As the PS4 programs write
// it (default, default_pbr, monkey_head, hair_config's DeferredNormalsAndZFill).
#ifndef RB4_DEFERRED_UTL_HLSL
#define RB4_DEFERRED_UTL_HLSL
#include "Common.hlsl"
#include "MaterialParams.hlsl"

// A normal as the G-buffer keeps it: x and z, and the sign of y in the 2-bit alpha (y is rebuilt from them).
float4 EncodeGBufferNormal(float3 n, float b)
{
   return float4(n.x * 0.5f + 0.5f, n.z * 0.5f + 0.5f, b, sign(n.y) * 0.5f + 0.5f);
}

void DeferredWriteGBufferNormal(float3 camspacePixelNormal, out float4 gbuffer)
{
   gbuffer = EncodeGBufferNormal(camspacePixelNormal, 0.0f);
}

// A macro: a MaterialParams passed to a function is copied whole, which reads the fields the G-buffer leaves out
// (alphaThreshold), and the PS4 programs bind nothing for those.
#define DeferredWriteToGBuffer(p, camspacePixelNormal, camspaceVertexNormal, color0, gbuffer1, gbuffer2) \
   { \
      (color0) = float4((p).color, (p).metallicity); \
      (gbuffer1) = EncodeGBufferNormal((camspacePixelNormal), (p).smoothness); \
      (gbuffer2) = EncodeGBufferNormal((camspaceVertexNormal), 0.0f); \
   }
#endif
