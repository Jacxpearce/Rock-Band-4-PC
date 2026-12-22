// A spot light's volume (a unit cone stretched to the light's cone, its base a cap of the sphere) and, for the pixels
// it covers, how much of the light reaches them: x lit or not. SOFTEN: and y the light's distance, z the blur's width,
// w 1. HALF_SIZE: from the nearest of the four depths around.
#include "Engine.hlsl"
#if HX_PROGRAM_TYPE == 1
cbuffer Camera : register(b2)
{
   float4 gCameraNearFarParams : packoffset(c0);
   float4 gCameraMiscParams : packoffset(c1);
   float4 gCameraViewExtents[4] : packoffset(c2); // the view's corners (xy near, zw far): top left, right, bottom
   row_major float4x4 gViewProjection : packoffset(c6);
};
cbuffer ClipPlanes : register(b3)
{
   float4 gClipPlanes[4];
};
cbuffer RndLightSpotDeferredShader : register(b8)
{
   float4 gLightMeshParams0; // the cap's half angle, near radius, far radius, height
   float2 gLightMeshParams1; // the sphere's radius, the cap's centre height
};
struct Input
{
   [[vk::location(0)]] float3 position : POSITION;
   [[vk::location(4)]] float3 color : COLOR0; // where on the volume: along it, on the cap, across the cap
   [[vk::location(8)]] float4 row0 : TEXCOORD8;
   [[vk::location(9)]] float4 row1 : TEXCOORD9;
   [[vk::location(10)]] float4 row2 : TEXCOORD10;
};
struct Output
{
   PARAM(0) float3 screenUV : TEXCOORD0;
   PARAM(1) float4 viewExtents : TEXCOORD1;
#if RB4_VS_CLIP_OUTPUT == 1
   float4 clipPlaneResults : SV_ClipDistance0;
#elif RB4_VS_CLIP_OUTPUT == 2
   [[vk::location(0)]] float4 clipPlaneResults : TEXCOORD15;
#else
   [[vk::location(15)]] float4 clipPlaneResults : TEXCOORD15;
#endif
   float4 position : SV_Position;
};
Output vshader(Input i)
{
   Output o;
   float s, c;
   sincos(gLightMeshParams0.x * i.color.z, s, c);
   float2 side = lerp(gLightMeshParams0.y * i.position.xy, gLightMeshParams0.z * i.position.xy, i.color.x);
   float2 xy = side + (gLightMeshParams1.x * s * i.position.xy - side) * i.color.y;
   float z = -gLightMeshParams0.w * i.color.x;
   z += (gLightMeshParams1.y - gLightMeshParams1.x * c - z) * i.color.y;
   float4 p = float4(xy, z, 1.0f);
   float4 world = float4(dot(i.row0, p), dot(i.row1, p), dot(i.row2, p), 1.0f);
   o.position = mul(gViewProjection, world);
   for (int k = 0; k < 4; ++k)
      o.clipPlaneResults[k] = dot(gClipPlanes[k], world);
   float w = o.position.w;
   float2 uv = o.position.xy / w * float2(0.5f, 0.5f) + 0.5f;
   uv.y = 1.0f - uv.y;
   float4 extents = lerp(lerp(gCameraViewExtents[0], gCameraViewExtents[1], uv.x),
                         lerp(gCameraViewExtents[2], gCameraViewExtents[3], uv.x), uv.y);
   o.screenUV = float3(uv, 1.0f) * w; // linear on the screen: the pixel program divides by z
   o.viewExtents = extents * w;
   return o;
}
#else
Texture2D gLinearDepthMap : register(t3);
SamplerState gLinearDepthMapSampler : register(s3);
Texture2DArray gShadowMap : register(t5);
SamplerState gShadowMapSampler : register(s5);
#if SOFTEN
RWTexture2D<float4> gTiledClassificationBuffer : register(u107);
cbuffer RenderTarget : register(b1)
{
   float2 gTargetDimensions;
};
#endif
cbuffer Camera : register(b2)
{
   float4 gCameraNearFarParams;
};
cbuffer RndShaderLightSpotShadowGen : register(b8)
{
   float4 gLightMeshParams0;
   float2 gLightMeshParams1;
   float4 gShadowParams;        // xy scale, zw offset of the shadow map's coordinates
   float4 gShadowNearFarParams;
   float gShadowOffset;
   float4 gSoftShadowParams;    // the blur's width near and far, over which distance, the tiles' size
   float3 gLightPosCamSpace;
   float4 gLightClipPlane;
   row_major float3x4 gCamToLightXfm;
   float gShadowMapIndex;
};
struct Input
{
   CLIP_INPUT
   PARAM(0) float3 screenUV : TEXCOORD0;
   PARAM(1) float4 viewExtents : TEXCOORD1;
};
float4 pshader(Input i) : SV_Target0
{
   CLIP(i)
   float2 uv = i.screenUV.xy / i.screenUV.z;
   float4 extents = i.viewExtents / i.screenUV.z;
#if HALF_SIZE
   float4 depths = gLinearDepthMap.GatherRed(gLinearDepthMapSampler, uv);
   float depth = min(min(depths.x, depths.y), min(depths.z, depths.w));
#else
   float depth = gLinearDepthMap.Sample(gLinearDepthMapSampler, uv).x;
#endif
   float2 xz = lerp(extents.xy, extents.zw, depth);
   float3 p = mul(gCamToLightXfm, float4(xz.x, gCameraNearFarParams.y * depth, xz.y, 1.0f));
   float2 at = gShadowParams.xy / p.z * p.xy + gShadowParams.zw;
   float stored = gShadowMap.SampleLevel(gShadowMapSampler, float3(at, trunc(gShadowMapIndex)), 0.0f).x;
   float occluder = gShadowOffset + gShadowNearFarParams.z / (gShadowNearFarParams.x + gShadowNearFarParams.w * stored);
   float lit = -p.z > occluder ? 0.0f : 1.0f;
#if SOFTEN
   gTiledClassificationBuffer[uint2(gTargetDimensions * uv) / uint(gSoftShadowParams.w)] = 0.333f;
   float width = lerp(gSoftShadowParams.x, gSoftShadowParams.y, saturate(abs(-p.z - occluder) / gSoftShadowParams.z));
   return float4(lit, -p.z, width, 1.0f);
#else
   return float4(lit, 0.0f, 0.0f, 0.0f);
#endif
}
#endif
