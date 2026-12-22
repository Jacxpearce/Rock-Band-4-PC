// RB4Recomp's own ColorUtl.hlsl (see Common.hlsl): hue (degrees), saturation and value.
#ifndef RB4_COLOR_UTL_HLSL
#define RB4_COLOR_UTL_HLSL
#include "Common.hlsl"

struct Hsv
{
   float h;
   float s;
   float v;
};

Hsv RgbToHsv(float3 c)
{
   c = saturate(c);
   float maxC = max(c.r, max(c.g, c.b));
   float minC = min(c.r, min(c.g, c.b));
   float d = maxC - minC;
   Hsv o;
   o.v = maxC;
   o.s = maxC > 0.0f ? d / maxC : 0.0f;
   float h = 0.0f;
   if (d > 0.0f)
   {
      if (maxC == c.r) h = (c.g - c.b) / d;
      else if (maxC == c.g) h = 2.0f + (c.b - c.r) / d;
      else h = 4.0f + (c.r - c.g) / d;
   }
   o.h = frac(h / 6.0f + 1.0f) * 360.0f;
   return o;
}

float3 HsvToRgb(Hsv c)
{
   float3 k = frac(c.h / 360.0f + float3(1.0f, 2.0f / 3.0f, 1.0f / 3.0f)) * 6.0f - 3.0f;
   return c.v * lerp(1.0f, saturate(abs(k) - 1.0f), c.s);
}

float3 HsvToFloat3(Hsv c) { return float3(c.h, c.s, c.v); }
Hsv Float3ToHsv(float3 c)
{
   Hsv o;
   o.h = c.x;
   o.s = c.y;
   o.v = c.z;
   return o;
}
float3 YCbCrToRgb(float3 c)
{
   // BT.709, as movie's PS4 program does it.
   float y = 1.1644f * c.x - 0.072775f;
   return float3(y + 1.7927f * c.z - 0.89635f, y - 0.2133f * c.y + 0.10665f - 0.5329f * c.z + 0.26645f,
                 y + 2.1124f * c.y - 1.0562f);
}
float4 YCbCrToRgb(float4 c) { return float4(YCbCrToRgb(c.xyz), c.w); }

#endif
