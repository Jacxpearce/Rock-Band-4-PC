// RB4Recomp's own ShaderGraphUtl.hlsl (see Common.hlsl): the shader graph nodes' helpers.
#ifndef RB4_SHADER_GRAPH_UTL_HLSL
#define RB4_SHADER_GRAPH_UTL_HLSL
#include "Common.hlsl"

float2 RotateUV(float2 uv, float2 pivot, float radians)
{
   float s, c;
   sincos(radians, s, c);
   float2 d = uv - pivot;
   return pivot + float2(d.x * c - d.y * s, d.x * s + d.y * c);
}

// Gradients over the UV square: 0 at the center, 1 at the edge (radial), by angle around the center, or by the
// distance to the square's or a polygon's edge.
float UVGradientRadialCheap(float2 uv) { return saturate(dot(uv * 2.0f - 1.0f, uv * 2.0f - 1.0f)); }
float UVGradientRadial(float2 uv) { return saturate(length(uv * 2.0f - 1.0f)); }
float UVGradientSquare(float2 uv)
{
   float2 d = abs(uv * 2.0f - 1.0f);
   return saturate(max(d.x, d.y));
}
float UVGradientAngle(float2 uv, float startRadians, bool clockwise)
{
   float2 d = uv * 2.0f - 1.0f;
   float a = atan2(clockwise ? -d.y : d.y, d.x) - startRadians;
   return frac(a / kTwoPi + 1.0f);
}
float UVGradientPolygon(float2 uv, int sides, float startRadians, bool clockwise)
{
   float2 d = uv * 2.0f - 1.0f;
   float a = atan2(clockwise ? -d.y : d.y, d.x) - startRadians;
   float sector = kTwoPi / max(sides, 3);
   return saturate(length(d) * cos(sector * 0.5f) / cos(a - sector * (floor(a / sector) + 0.5f)));
}

float3 Checkerboard(float2 uv, float3 colorA, float3 colorB, float2 tiles)
{
   float2 cell = floor(uv * tiles);
   return fmod(abs(cell.x + cell.y), 2.0f) < 1.0f ? colorA : colorB;
}

float2 PincushionDistortUV(float2 uv, float amount)
{
   float2 d = uv * 2.0f - 1.0f;
   return (d * (1.0f + amount * dot(d, d))) * 0.5f + 0.5f;
}
float2 BarrelDistortUV(float2 uv, float amount)
{
   float2 d = uv * 2.0f - 1.0f;
   return (d * (1.0f - amount * dot(d, d))) * 0.5f + 0.5f;
}

// A sphere map's UV for a camera-space reflection vector.
float2 CalcSphereMapUV(float3 r)
{
   float3 v = float3(r.x, r.z, -r.y);
   float m = 2.0f * sqrt(v.x * v.x + v.y * v.y + (v.z + 1.0f) * (v.z + 1.0f));
   return float2(v.x / m + 0.5f, 0.5f - v.y / m);
}

float CalcApproxFresnel(float3 viewVector, float3 normal, float power)
{
   return pow(1.0f - saturate(dot(normalize(viewVector), normalize(normal))), power);
}

float3 NormalizeLuminance(float3 color, float luminance)
{
   return color * (luminance / max(CalcLuminance(color), 1e-4f));
}

float3 YCbCrToRgb(float3 c)
{
   float y = 1.164383f * (c.x - 0.0625f);
   float cb = c.y - 0.5f;
   float cr = c.z - 0.5f;
   return float3(y + 1.596027f * cr, y - 0.391762f * cb - 0.812968f * cr, y + 2.017232f * cb);
}
float4 YCbCrToRgb(float4 c) { return float4(YCbCrToRgb(c.xyz), c.w); }

float3 ColorDodge(float3 base, float3 blend) { return saturate(base / max(1.0f - blend, 1e-4f)); }

bool UVWithinRange(float2 uv) { return all(uv == saturate(uv)); }

// A decal's projector-space position (xy the UV, z the depth across it) from its instance's transform.
float3 CalcProjectedUVW(float3 worldPos, float3 instancePos, float3 invTransposeX, float3 invTransposeY,
                        float3 invTransposeZ)
{
   float3 d = worldPos - instancePos;
   return float3(dot(d, invTransposeX), dot(d, invTransposeY), dot(d, invTransposeZ)) * 0.5f + 0.5f;
}
#endif
