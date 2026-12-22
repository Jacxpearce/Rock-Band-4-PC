// Volumetric fog, step 1: for each cell of a volume laid over the view, the light the fog in it scatters toward the
// eye (rgb) and the fog's density there (w).
#include "Engine.hlsl"
#include "../TiledLights.hlsl"
Texture2D gSkyTex : register(t0);
Texture2D gHeightWaveform : register(t1);      // 1D: our 1D textures are 2D, one row high
Texture2DArray gFunctionTable : register(t2);  // 1D array: the same
Texture2DArray gSpotShadowMapArray : register(t3);
StructuredBuffer<CSLightPoint> gPointLights : register(t4);
StructuredBuffer<CSLightSpot> gSpotLights : register(t5);
StructuredBuffer<CSLightDirectional> gDirectionalLights : register(t6);
StructuredBuffer<uint> gLightIds : register(t7);
StructuredBuffer<CSLightIdRange> gLightIdRanges : register(t8);
SamplerState gHeightWaveformSampler : register(s1);
SamplerState gFunctionTableSampler : register(s2);
SamplerState gSpotShadowMapArraySampler : register(s3);
RWTexture3D<float4> gOutputTex : register(u100);
cbuffer RndCShaderVScatCalcDensityInscattering : register(b8)
{
   uint gIsStereo : packoffset(c0);
   float gNumDirectionalLights : packoffset(c1);
   float gFogDensity : packoffset(c2);
   float gVolumetricLightingIntensity : packoffset(c3);
   float2 gDepthFracOffsetParams : packoffset(c4); // the fog's range in the camera's: scale, offset
   float2 gDimensions : packoffset(c5);
   float3 gVolumeDim : packoffset(c6);
   float2 gSkyTexDim : packoffset(c7);
   float2 gTileCounts : packoffset(c8);
   float2 gHeightParams : packoffset(c9);
   float4 gCamNearFarParams : packoffset(c10); // near, far, their product, far - near
   row_major float3x4 gCamWorldXfmInv : packoffset(c11);
   float3 gFrustumCorners[8] : packoffset(c14); // near, then far
};
static const uint kTile = 32;
static const uint kSlices = 8;

uint LightId(uint i)
{
   return gLightIds[i >> 1] >> ((i & 1) * 16) & 0xffff;
}
float FunctionTable(float row, float u)
{
   return gFunctionTable.SampleLevel(gFunctionTableSampler, float3(u, 0.0f, trunc(row)), 0.0f).x;
}
// The pixel of a picture `size` wide that cell `i` of `count` starts at.
uint PixelOf(float i, float size, float count)
{
   return min(uint(round(i * float(uint(size)) / float(uint(count)))), uint(size) - 1);
}
float3 Corner(uint first, float2 uv)
{
   return lerp(lerp(gFrustumCorners[first], gFrustumCorners[first + 1], uv.x),
               lerp(gFrustumCorners[first + 2], gFrustumCorners[first + 3], uv.x), uv.y);
}
float3 PointLight(CSLightPoint l, float3 position)
{
   if (l.isVolumetric == 0)
      return 0.0f;
   float3 local = mul(l.worldToLightXfm, float4(position, 1.0f));
   return l.color * FunctionTable(l.falloffParams.z, l.falloffParams.x * length(local) + l.falloffParams.y);
}
float3 SpotLight(CSLightSpot l, float3 position)
{
   if (l.isVolumetric == 0)
      return 0.0f;
   float3 local = mul(l.worldToLightXfm, float4(position, 1.0f));
   float distance = length(local);
   float4 d = l.distanceFalloffParams;
   float lit = FunctionTable(d.z, d.x * max(0.0f, distance - d.w) + d.y) *
               FunctionTable(l.angleFalloffParams.z,
                             l.angleFalloffParams.x / distance * -local.z + l.angleFalloffParams.y) *
               (-d.w >= local.z ? 1.0f : 0.0f);
   if ((l.shadowCastContext & 1) != 0 && l.shadowDepthMapIndex >= 0)
   {
      float2 uv = l.shadowParams.zw + local.xy * (l.shadowParams.xy / local.z);
      float depth = gSpotShadowMapArray.SampleLevel(gSpotShadowMapArraySampler,
                                                    float3(uv, round(float(l.shadowDepthMapIndex))), 0.0f).x;
      float occluder = l.shadowNearFarParams.z / (l.shadowNearFarParams.x + l.shadowNearFarParams.w * depth);
      lit *= -local.z > occluder ? 0.0f : 1.0f;
   }
   return l.color * lit;
}
[numthreads(4, 4, 4)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   float row = float(uint(gVolumeDim.y) - 1 - id.y); // the volume's rows go up, the screen's down
   float2 uv = (float2(id.x, row) + 0.5f) / gVolumeDim.xy;
   float depth = saturate(gDepthFracOffsetParams.y + gDepthFracOffsetParams.x * ((float(id.z) + 0.5f) / gVolumeDim.z));
   float3 position = lerp(Corner(0, uv), Corner(4, uv), depth);

   // The tile of lights this cell is in.
   uint tileX = gIsStereo != 0 ? min(uint(gTileCounts.x * uv.x), uint(gTileCounts.x) - 1)
                               : PixelOf(float(id.x), gDimensions.x, gVolumeDim.x) / kTile;
   uint tileY = PixelOf(row, gDimensions.y, gVolumeDim.y) / kTile;
   float along = saturate((mul(gCamWorldXfmInv, float4(position, 1.0f)).y - gCamNearFarParams.x) / gCamNearFarParams.w);
   uint slice = min(kSlices - 1, uint(float(kSlices) * along));
   CSLightIdRange range = gLightIdRanges[(slice * uint(gTileCounts.y) + tileY) * uint(gTileCounts.x) + tileX];

   float3 light = 0.0f;
   uint first = range.numProbes + range.startIndex;
   uint i;
   for (i = 0; i < range.numLights[0]; ++i)
      light += PointLight(gPointLights[LightId(first + i)], position);
   first += range.numLights[0];
   for (i = 0; i < range.numLights[2]; ++i)
      light += SpotLight(gSpotLights[LightId(first + i)], position);
   for (int k = 0; k < int(gNumDirectionalLights); ++k)
      light += gDirectionalLights[k].color * float(gDirectionalLights[k].isVolumetric);

   uint2 skyPixel = uint2(PixelOf(float(id.x), gSkyTexDim.x, gVolumeDim.x), PixelOf(row, gSkyTexDim.y, gVolumeDim.y));
   float3 sky = gSkyTex.Load(int3(skyPixel, 0)).rgb;
   float density = gFogDensity * gHeightWaveform.SampleLevel(
      gHeightWaveformSampler, float2(gHeightParams.x * position.z + gHeightParams.y, 0.5f), 0.0f).x;
   // The same in every direction: 1 / 4 pi.
   gOutputTex[id] = float4((sky + gVolumetricLightingIntensity * light) * density * 0.0795775f, density);
}
