// What a mesh is drawn with when its material is missing or broken: a checkerboard. SKINNED: on a skeleton.
#include "Engine.hlsl"
#if HX_PROGRAM_TYPE == 1
cbuffer Camera : register(b2)
{
   row_major float4x4 gViewProjection : packoffset(c6);
};
struct Input
{
   [[vk::location(0)]] float3 position : POSITION;
   [[vk::location(5)]] float2 uv : TEXCOORD0;
#if SKINNED
   [[vk::location(6)]] float4 boneWeights : BLENDWEIGHT;
   [[vk::location(7)]] uint4 boneIndices : BLENDINDICES;
#endif
   [[vk::location(8)]] float4 row0 : TEXCOORD8;
   [[vk::location(9)]] float4 row1 : TEXCOORD9;
   [[vk::location(10)]] float4 row2 : TEXCOORD10;
};
#if SKINNED
cbuffer Skeleton : register(b4)
{
   row_major float3x4 gSkeletonBoneXfms[256];
};
#endif
struct Output
{
   PARAM(0) float2 uv : TEXCOORD0;
   float4 position : SV_Position;
};
Output vshader(Input i)
{
   Output o;
   float4 p = float4(i.position, 1.0f);
#if SKINNED
   float3 skinned = 0.0f;
   for (int k = 0; k < 4; ++k)
      skinned += i.boneWeights[k] * mul(gSkeletonBoneXfms[i.boneIndices[k]], p);
   p.xyz = skinned;
#endif
   o.uv = i.uv;
   o.position = mul(gViewProjection, float4(dot(i.row0, p), dot(i.row1, p), dot(i.row2, p), 1.0f));
   return o;
}
#else
float4 pshader(FullscreenInput i) : SV_Target0
{
   CLIP(i)
   float2 cell = sign(i.uv) * frac(abs(2.0f * i.uv)) * 0.5f;
   float odd = (cell.x <= 0.25f) != (cell.y <= 0.25f) ? 1.0f : 0.0f;
   return float4(1.0f, 0.5f * odd, 1.0f - odd, 1.0f);
}
#endif
