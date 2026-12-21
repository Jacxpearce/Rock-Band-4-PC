// RB4Recomp's own AngleUtl.hlsl (see Common.hlsl): angles in degrees.
#ifndef RB4_ANGLE_UTL_HLSL
#define RB4_ANGLE_UTL_HLSL
#include "Common.hlsl"

float WrapDegrees0_360(float a) { return a - floor(a / 360.0f) * 360.0f; }
float2 WrapDegrees0_360(float2 a) { return a - floor(a / 360.0f) * 360.0f; }
float3 WrapDegrees0_360(float3 a) { return a - floor(a / 360.0f) * 360.0f; }
float4 WrapDegrees0_360(float4 a) { return a - floor(a / 360.0f) * 360.0f; }
float AddDegrees(float a, float b) { return WrapDegrees0_360(a + b); }
// Along the shorter way round.
float LerpDegrees(float a, float b, float t)
{
   float d = WrapDegrees0_360(b - a + 180.0f) - 180.0f;
   return WrapDegrees0_360(a + d * t);
}
#endif
