// A flare's box, counting its visible pixels.
#include "Engine.hlsl"
cbuffer Camera : register(b2)
{
   row_major float4x4 gViewProjection : packoffset(c6); // gCameraRTSlicedData's first
};
struct Input
{
   [[vk::location(0)]] float3 position : POSITION;
   [[vk::location(8)]] float4 row0 : TEXCOORD8;
   [[vk::location(9)]] float4 row1 : TEXCOORD9;
   [[vk::location(10)]] float4 row2 : TEXCOORD10;
};
float4 vshader(Input i) : SV_Position
{
   float4 p = float4(i.position, 1.0f);
   return mul(gViewProjection, float4(dot(i.row0, p), dot(i.row1, p), dot(i.row2, p), 1.0f));
}
#if HX_PROGRAM_TYPE == 2
cbuffer RndShaderOcclusionQuery : register(b8)
{
   float gCoverageId;
};
RWStructuredBuffer<uint> gCoverage : register(u107);
float4 pshader() : SV_Target0
{
   InterlockedAdd(gCoverage[uint(round(gCoverageId))], 1u);
   return 0.0f;
}
#endif
