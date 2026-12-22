// RB4Recomp's own ShaderGraphUtl.hlsl (see Common.hlsl): the shader graph nodes' helpers.
#ifndef RB4_SHADER_GRAPH_UTL_HLSL
#define RB4_SHADER_GRAPH_UTL_HLSL
#include "Common.hlsl"

float2 RotateUV(float2 uv, float2 pivot, float radians)
{
   float s, c;
   sincos(radians, s, c);
   float2 d = uv - pivot;
   return pivot + float2(d.x * c + d.y * s, d.y * c - d.x * s);  // clockwise, as the game's programs turn it
}

// Gradients over the UV square: 0 at the center, 1 at the edge (radial), by angle around the center, or by the
// distance to the square's or a polygon's edge.
float UVGradientRadialCheap(float2 uv) { return saturate(dot(uv * 2.0f - 1.0f, uv * 2.0f - 1.0f)); }
float UVGradientRadial(float2 uv) { return saturate(length(uv * 2.0f - 1.0f)); }
float UVGradientSquare(float2 uv)
{
   float2 d = abs(uv * 2.0f - 1.0f);
   return max(d.x, d.y);
}
float UVGradientAngle(float2 uv, float startRadians, bool clockwise)
{
   // From the bottom of the v axis, as the PS4 programs do it (fx_laurels, history_background).
   float2 d = uv * 2.0f - 1.0f;
   d *= rsqrt(dot(d, d));
   float a = asin(-d.x);
   if (!(-d.y >= 0.0f)) a = kPi - a;
   a = clockwise ? a : -a;
   return frac(2.0f - (a + startRadians) / kTwoPi);
}
// default_decal_lit's PS4 program: turned to the nearest side, the distance across it, 1 at the centre and 0 at the
// side. startRadians (always 0) and clockwise (always true) are not read. // inferred for other values
float UVGradientPolygon(float2 uv, int sides, float startRadians, bool clockwise)
{
   float2 d = uv * 2.0f - 1.0f;
   float a = asin(d.x * rsqrt(dot(d, d)));
   if (d.y < 0.0f)
   {
      a = kPi - a;
   }
   float turn = -(kTwoPi / sides) * floor(sides * frac(a / kTwoPi) + 0.5f);
   float edge = cos(kPi / sides);
   float across = d.y * cos(turn) - d.x * sin(turn);
   return edge >= across ? 1.0f - across / edge : 0.0f;
}

float3 Checkerboard(float2 uv, float3 colorA, float3 colorB, float2 tiles)
{
   float2 size = 1.0f / tiles;
   float2 inPair = uv + 2.0f * size * -floor(uv / (2.0f * size));
   return ((size.x >= inPair.x) != (size.y >= inPair.y)) ? colorB : colorA;
}

float2 PincushionDistortUV(float2 uv, float amount)
{
   float2 d = uv * 2.0f - 1.0f;
   return (d / (1.0f + amount * dot(d, d))) * 0.5f + 0.5f;
}
float2 BarrelDistortUV(float2 uv, float amount)
{
   float2 d = uv * 2.0f - 1.0f;
   return (d * (1.0f + amount * dot(d, d))) * 0.5f + 0.5f;
}

// A latitude-longitude map's UV for a direction (z up), as the game's programs compute it: the angle around z from +x
// over 2 pi, and the angle from +z over pi.
float2 CalcSphereMapUV(float3 r)
{
   float lenXY = length(r.xy);
   float around = lenXY != 0.0f ? acos(r.x / lenXY) : 0.0f;
   if (r.y < 0.0f)
      around = kTwoPi - around;
   return float2(around / kTwoPi, acos(r.z / max(length(r), 0.0001f)) / kPi);
}

float CalcApproxFresnel(float3 viewVector, float3 normal, float power)
{
   return pow(saturate(1.0f - dot(viewVector, normal)), power);
}

float3 NormalizeLuminance(float3 color, float luminance)
{
   return color * (luminance / max(CalcLuminance(color), 1e-4f));
}

float3 ColorDodge(float3 base, float3 blend) { return saturate(base / (1.0f - blend)); }

bool UVWithinRange(float2 uv) { return all(uv == saturate(uv)); }

// A decal's projector-space position (xy the UV, z the depth across it) from its instance's transform.
float3 CalcProjectedUVW(float3 worldPos, float3 instancePos, float3 invTransposeX, float3 invTransposeY,
                        float3 invTransposeZ)
{
   float3 d = worldPos - instancePos;
   return float3(0.5f + dot(d, invTransposeX), 0.5f - dot(d, invTransposeY), 0.5f + dot(d, invTransposeZ));
}
#endif
