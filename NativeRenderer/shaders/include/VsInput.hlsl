// RB4Recomp's own VsInput.hlsl (see Common.hlsl): a vertex as the game's vertex buffers give it (RawVsInput: the
// attributes and locations of the compiled vertex programs' reflection), and as the sources use it (VsInput).
// RB4_VS_SKINNED (1 or 0) picks the skinned or the static permutation, as the game compiles both.
#ifndef RB4_VS_INPUT_HLSL
#define RB4_VS_INPUT_HLSL
#include "Common.hlsl"

#ifndef RB4_VS_SKINNED
#define RB4_VS_SKINNED 0
#endif

struct RawVsInput
{
   [[vk::location(0)]] float3 position : POSITION;
   [[vk::location(1)]] float3 normal : NORMAL;
   [[vk::location(2)]] float3 tangent : TANGENT;
   [[vk::location(3)]] float3 bitangent : BINORMAL;
   [[vk::location(4)]] float4 color : COLOR0;
   [[vk::location(5)]] float4 uv01 : TEXCOORD0;
#if RB4_VS_SKINNED
   [[vk::location(6)]] float4 boneWeights : BLENDWEIGHT;
   [[vk::location(7)]] uint4 boneIndices : BLENDINDICES;
#endif
   // Per instance: its transform's rows, their inverse transpose, how it faces the camera, and extra data.
   [[vk::location(8)]] float4 worldXfm0 : TEXCOORD8;
   [[vk::location(9)]] float4 worldXfm1 : TEXCOORD9;
   [[vk::location(10)]] float4 worldXfm2 : TEXCOORD10;
   [[vk::location(11)]] float3 worldXfmInvTranspose0 : TEXCOORD11;
   [[vk::location(12)]] float3 worldXfmInvTranspose1 : TEXCOORD12;
   [[vk::location(13)]] float3 worldXfmInvTranspose2 : TEXCOORD13;
   [[vk::location(14)]] uint billboardType : TEXCOORD14;
   [[vk::location(15)]] float4 instanceExtra0 : TEXCOORD15;
   [[vk::location(16)]] float4 instanceExtra1 : TEXCOORD16;
};

struct VsInput
{
   float3 worldPos;
   float3 worldNormal;
   float3 worldTangent;
   float3 worldBitangent;
   float2 uv0;
   float2 uv1;
   float4 color;
   float4 instanceExtra0;
   float4 instanceExtra1;
   float3x4 worldXfm;
   float3x4 worldXfmInverseTranspose;
   uint billboardType;
};

cbuffer Skeleton : register(b4)
{
   row_major float3x4 gSkeletonBoneXfms[256] : packoffset(c0);
};

// The vertex in its object's space (skinned in the skinned permutation): worldPos and the other world-space fields
// hold object-space values until ApplyVsInputWorldXfm.
VsInput ExtractVsInputLocalRaw(RawVsInput raw)
{
   VsInput v = (VsInput)0;
   float3 position = raw.position;
   float3 normal = raw.normal;
   float3 tangent = raw.tangent;
   float3 bitangent = raw.bitangent;
#if RB4_VS_SKINNED
   float3x4 skin = gSkeletonBoneXfms[raw.boneIndices.x] * raw.boneWeights.x +
                   gSkeletonBoneXfms[raw.boneIndices.y] * raw.boneWeights.y +
                   gSkeletonBoneXfms[raw.boneIndices.z] * raw.boneWeights.z +
                   gSkeletonBoneXfms[raw.boneIndices.w] * raw.boneWeights.w;
   position = Transform(position, skin);
   normal = Rotate(normal, skin);
   tangent = Rotate(tangent, skin);
   bitangent = Rotate(bitangent, skin);
#endif
   v.worldPos = position;
   v.worldNormal = normal;
   v.worldTangent = tangent;
   v.worldBitangent = bitangent;
   v.uv0 = raw.uv01.xy;
   v.uv1 = raw.uv01.zw;
   v.color = raw.color;
   v.instanceExtra0 = raw.instanceExtra0;
   v.instanceExtra1 = raw.instanceExtra1;
   v.worldXfm = float3x4(raw.worldXfm0, raw.worldXfm1, raw.worldXfm2);
   v.worldXfmInverseTranspose = float3x4(float4(raw.worldXfmInvTranspose0, 0.0f), float4(raw.worldXfmInvTranspose1, 0.0f),
                                         float4(raw.worldXfmInvTranspose2, 0.0f));
   v.billboardType = raw.billboardType;
   return v;
}
#define ExtractVsInputLocal(raw, bones) ExtractVsInputLocalRaw(raw)

// shortcut: billboards (billboardType != 0) are not turned to the camera yet; M3 adds it from what the game draws.
void CalcVsInputBillboarding(inout VsInput v, float3 camPos)
{
}

void ApplyVsInputWorldXfm(inout VsInput v)
{
   v.worldPos = Transform(v.worldPos, v.worldXfm);
   v.worldNormal = normalize(Rotate(v.worldNormal, v.worldXfmInverseTranspose));
   v.worldTangent = normalize(Rotate(v.worldTangent, v.worldXfm));
   v.worldBitangent = normalize(Rotate(v.worldBitangent, v.worldXfm));
}
#endif
