// RB4Recomp's own VsInput.hlsl (see Common.hlsl): a vertex as the vertex buffers give it (RawVsInput), and as
// the sources use it (VsInput). shortcut: the attribute layout is provisional until M2 reads the game's
// vertex formats; skinning uses 4 bones.
#ifndef RB4_VS_INPUT_HLSL
#define RB4_VS_INPUT_HLSL
#include "Common.hlsl"

#define RB4_MAX_BONES 128

struct RawVsInput
{
   float3 position : POSITION;
   float3 normal : NORMAL;
   float4 tangent : TANGENT;
   float2 uv0 : TEXCOORD0;
   float2 uv1 : TEXCOORD1;
   float4 color : COLOR0;
   uint4 boneIndices : BLENDINDICES;
   float4 boneWeights : BLENDWEIGHT;
   float4 worldXfm0 : TEXCOORD4;
   float4 worldXfm1 : TEXCOORD5;
   float4 worldXfm2 : TEXCOORD6;
   float4 instanceExtra0 : TEXCOORD7;
   float4 instanceExtra1 : TEXCOORD8;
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
};

cbuffer Skeleton : register(b3)
{
   float3x4 gSkeletonBoneXfms[RB4_MAX_BONES];
};

// The vertex in its object's space: skinned when it has bone weights. worldPos and the other world-space
// fields hold object-space values until ApplyVsInputWorldXfm.
VsInput ExtractVsInputLocalSkinned(RawVsInput raw)
{
   VsInput v = (VsInput)0;
   float3 position = raw.position;
   float3 normal = raw.normal;
   float3 tangent = raw.tangent.xyz;
   float weight = dot(raw.boneWeights, 1.0f);
   if (weight > 0.0f)
   {
      float3x4 skin = gSkeletonBoneXfms[raw.boneIndices.x] * raw.boneWeights.x + gSkeletonBoneXfms[raw.boneIndices.y] * raw.boneWeights.y +
                      gSkeletonBoneXfms[raw.boneIndices.z] * raw.boneWeights.z + gSkeletonBoneXfms[raw.boneIndices.w] * raw.boneWeights.w;
      position = Transform(position, skin);
      normal = Rotate(normal, skin);
      tangent = Rotate(tangent, skin);
   }
   v.worldPos = position;
   v.worldNormal = normal;
   v.worldTangent = tangent;
   v.worldBitangent = cross(normal, tangent) * (raw.tangent.w < 0.0f ? -1.0f : 1.0f);
   v.uv0 = raw.uv0;
   v.uv1 = raw.uv1;
   v.color = raw.color;
   v.instanceExtra0 = raw.instanceExtra0;
   v.instanceExtra1 = raw.instanceExtra1;
   v.worldXfm = float3x4(raw.worldXfm0, raw.worldXfm1, raw.worldXfm2);
   // The inverse transpose of the rotation part (its translation is not used).
   float3x3 r = (float3x3)v.worldXfm;
   float3x3 c = float3x3(cross(r[1], r[2]), cross(r[2], r[0]), cross(r[0], r[1]));
   float det = dot(r[0], c[0]);
   c /= (abs(det) > 1e-12f ? det : 1.0f);
   v.worldXfmInverseTranspose = float3x4(float4(c[0], 0.0f), float4(c[1], 0.0f), float4(c[2], 0.0f));
   return v;
}
#define ExtractVsInputLocal(raw, bones) ExtractVsInputLocalSkinned(raw)

// shortcut: no billboarding yet (the camera-facing sprites); M3 adds it from what the game draws.
void CalcVsInputBillboarding(inout VsInput v, float3 camPos)
{
}

void ApplyVsInputWorldXfm(inout VsInput v)
{
   v.worldPos = Transform(v.worldPos, v.worldXfm);
   v.worldNormal = normalize(mul((float3x3)v.worldXfmInverseTranspose, v.worldNormal));
   v.worldTangent = normalize(Rotate(v.worldTangent, v.worldXfm));
   v.worldBitangent = normalize(Rotate(v.worldBitangent, v.worldXfm));
}
#endif
