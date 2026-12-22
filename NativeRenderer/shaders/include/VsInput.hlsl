// RB4Recomp's own VsInput.hlsl (see Common.hlsl): a vertex as the game's vertex buffers give it (RawVsInput: the
// attributes and locations of the compiled vertex programs' reflection), and as the sources use it (VsInput).
// RB4_VS_SKINNED (1 or 0) picks the skinned or the static permutation, as the game compiles both.
#ifndef RB4_VS_INPUT_HLSL
#define RB4_VS_INPUT_HLSL
#include "Common.hlsl"

#ifndef RB4_VS_SKINNED
#define RB4_VS_SKINNED 0
#endif

// RB4_VS_INPUTS: a mask of the attributes the program reads (bit N for location N, Forge's semantic), as a
// pipeline must give every input its shader has (the native materials compile each program with its own).
#ifndef RB4_VS_INPUTS
#define RB4_VS_INPUTS 0x1FFFF
#endif
#define RB4_HAS_INPUT(n) ((RB4_VS_INPUTS >> (n)) & 1)

struct RawVsInput
{
#if RB4_HAS_INPUT(0)
   [[vk::location(0)]] float3 position : POSITION;
#endif
#if RB4_HAS_INPUT(1)
   [[vk::location(1)]] float3 normal : NORMAL;
#endif
#if RB4_HAS_INPUT(2)
   [[vk::location(2)]] float3 tangent : TANGENT;
#endif
#if RB4_HAS_INPUT(3)
   [[vk::location(3)]] float3 bitangent : BINORMAL;
#endif
#if RB4_HAS_INPUT(4)
   [[vk::location(4)]] float4 color : COLOR0;
#endif
#if RB4_HAS_INPUT(5)
   [[vk::location(5)]] float4 uv01 : TEXCOORD0;
#endif
#if RB4_VS_SKINNED && RB4_HAS_INPUT(6)
   [[vk::location(6)]] float4 boneWeights : BLENDWEIGHT;
#endif
#if RB4_VS_SKINNED && RB4_HAS_INPUT(7)
   [[vk::location(7)]] uint4 boneIndices : BLENDINDICES;
#endif
   // Per instance: its transform's rows, their inverse transpose, how it faces the camera, and extra data.
#if RB4_HAS_INPUT(8)
   [[vk::location(8)]] float4 worldXfm0 : TEXCOORD8;
#endif
#if RB4_HAS_INPUT(9)
   [[vk::location(9)]] float4 worldXfm1 : TEXCOORD9;
#endif
#if RB4_HAS_INPUT(10)
   [[vk::location(10)]] float4 worldXfm2 : TEXCOORD10;
#endif
#if RB4_HAS_INPUT(11)
   [[vk::location(11)]] float3 worldXfmInvTranspose0 : TEXCOORD11;
#endif
#if RB4_HAS_INPUT(12)
   [[vk::location(12)]] float3 worldXfmInvTranspose1 : TEXCOORD12;
#endif
#if RB4_HAS_INPUT(13)
   [[vk::location(13)]] float3 worldXfmInvTranspose2 : TEXCOORD13;
#endif
#if RB4_HAS_INPUT(14)
   [[vk::location(14)]] uint billboardType : TEXCOORD14;
#endif
#if RB4_HAS_INPUT(15)
   [[vk::location(15)]] float4 instanceExtra0 : TEXCOORD15;
#endif
#if RB4_HAS_INPUT(16)
   [[vk::location(16)]] float4 instanceExtra1 : TEXCOORD16;
#endif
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
// An attribute the program does not read (RB4_VS_INPUTS) keeps its default: the PS4 program only fetches what its
// source uses, so a default never reaches its output.
VsInput ExtractVsInputLocalRaw(RawVsInput raw)
{
   VsInput v = (VsInput)0;
   float3 position = float3(0.0f, 0.0f, 0.0f);
   float3 normal = float3(0.0f, 0.0f, 1.0f);
   float3 tangent = float3(1.0f, 0.0f, 0.0f);
   float3 bitangent = float3(0.0f, 1.0f, 0.0f);
   float4 uv01 = float4(0.0f, 0.0f, 0.0f, 0.0f);
   v.color = float4(1.0f, 1.0f, 1.0f, 1.0f);
   float4 xfm0 = float4(1.0f, 0.0f, 0.0f, 0.0f), xfm1 = float4(0.0f, 1.0f, 0.0f, 0.0f), xfm2 = float4(0.0f, 0.0f, 1.0f, 0.0f);
   float3 inv0 = xfm0.xyz, inv1 = xfm1.xyz, inv2 = xfm2.xyz;
#if RB4_HAS_INPUT(0)
   position = raw.position;
#endif
#if RB4_HAS_INPUT(1)
   normal = raw.normal;
#endif
#if RB4_HAS_INPUT(2)
   tangent = raw.tangent;
#endif
#if RB4_HAS_INPUT(3)
   bitangent = raw.bitangent;
#endif
#if RB4_HAS_INPUT(4)
   v.color = raw.color;
#endif
#if RB4_HAS_INPUT(5)
   uv01 = raw.uv01;
#endif
#if RB4_VS_SKINNED && RB4_HAS_INPUT(6) && RB4_HAS_INPUT(7)
   float3x4 skin = gSkeletonBoneXfms[raw.boneIndices.x] * raw.boneWeights.x +
                   gSkeletonBoneXfms[raw.boneIndices.y] * raw.boneWeights.y +
                   gSkeletonBoneXfms[raw.boneIndices.z] * raw.boneWeights.z +
                   gSkeletonBoneXfms[raw.boneIndices.w] * raw.boneWeights.w;
   position = Transform(position, skin);
   normal = Rotate(normal, skin);
   tangent = Rotate(tangent, skin);
   bitangent = Rotate(bitangent, skin);
#endif
#if RB4_HAS_INPUT(8)
   xfm0 = raw.worldXfm0;
#endif
#if RB4_HAS_INPUT(9)
   xfm1 = raw.worldXfm1;
#endif
#if RB4_HAS_INPUT(10)
   xfm2 = raw.worldXfm2;
#endif
#if RB4_HAS_INPUT(11)
   inv0 = raw.worldXfmInvTranspose0;
#endif
#if RB4_HAS_INPUT(12)
   inv1 = raw.worldXfmInvTranspose1;
#endif
#if RB4_HAS_INPUT(13)
   inv2 = raw.worldXfmInvTranspose2;
#endif
#if RB4_HAS_INPUT(14)
   v.billboardType = raw.billboardType;
#endif
#if RB4_HAS_INPUT(15)
   v.instanceExtra0 = raw.instanceExtra0;
#endif
#if RB4_HAS_INPUT(16)
   v.instanceExtra1 = raw.instanceExtra1;
#endif
   v.worldPos = position;
   v.worldNormal = normal;
   v.worldTangent = tangent;
   v.worldBitangent = bitangent;
   v.uv0 = uv01.xy;
   v.uv1 = uv01.zw;
   v.worldXfm = float3x4(xfm0, xfm1, xfm2);
   v.worldXfmInverseTranspose = float3x4(float4(inv0, 0.0f), float4(inv1, 0.0f), float4(inv2, 0.0f));
   return v;
}
#define ExtractVsInputLocal(raw, bones) ExtractVsInputLocalRaw(raw)

// Turns the instance to the camera as the game's vertex programs do, keeping each axis's scale. Its y axis points
// away from the camera: fully (billboardType 1, x level), level (2, z up) or about its own z axis (3).
void CalcVsInputBillboarding(inout VsInput v, float3 camPos)
{
   if (v.billboardType < 1 || v.billboardType > 3)
      return;
   float3 pos = GetTransformPos(v.worldXfm);
   float3 colX = float3(v.worldXfm[0].x, v.worldXfm[1].x, v.worldXfm[2].x);
   float3 colY = float3(v.worldXfm[0].y, v.worldXfm[1].y, v.worldXfm[2].y);
   float3 colZ = float3(v.worldXfm[0].z, v.worldXfm[1].z, v.worldXfm[2].z);
   float3 scale = float3(length(colX), length(colY), length(colZ));
   float3 f = normalize(pos - camPos);
   float2 n = normalize(f.xy);
   float3 x = float3(n.y, -n.x, 0.0f), y, z;
   if (v.billboardType == 1)
   {
      y = f;
      z = cross(x, y);
   }
   else if (v.billboardType == 2)
   {
      y = float3(n, 0.0f);
      z = float3(0.0f, 0.0f, 1.0f);
   }
   else
   {
      z = colZ / scale.z;
      x = normalize(cross(f, z));
      y = cross(z, x);
   }
   float3 a = x * scale.x, b = y * scale.y, c = z * scale.z;
   v.worldXfm = float3x4(float4(a.x, b.x, c.x, pos.x), float4(a.y, b.y, c.y, pos.y), float4(a.z, b.z, c.z, pos.z));
   a = x / scale.x, b = y / scale.y, c = z / scale.z;
   v.worldXfmInverseTranspose = float3x4(float4(a.x, b.x, c.x, 0.0f), float4(a.y, b.y, c.y, 0.0f),
                                         float4(a.z, b.z, c.z, 0.0f));
}

void ApplyVsInputWorldXfm(inout VsInput v)
{
   v.worldPos = Transform(v.worldPos, v.worldXfm);
   v.worldNormal = normalize(Rotate(v.worldNormal, v.worldXfmInverseTranspose));
   v.worldTangent = normalize(Rotate(v.worldTangent, v.worldXfm));
   v.worldBitangent = normalize(Rotate(v.worldBitangent, v.worldXfm));
}
#endif
