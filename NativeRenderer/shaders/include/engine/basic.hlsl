// Flat or textured shapes: the engine's 2D rectangles and debug drawing. TEXTURED: times a texture. RED_AS_ALPHA: the
// texture's red is its alpha. ALPHA_CUT: clear pixels are left out.
#include "Engine.hlsl"
#if HX_PROGRAM_TYPE == 1
cbuffer Camera : register(b2)
{
   float4 gCameraNearFarParams : packoffset(c0);
   float4 gCameraMiscParams : packoffset(c1);
   float4 gCameraViewExtents[4] : packoffset(c2);
   row_major float4x4 gViewProjection : packoffset(c6);
};
cbuffer ClipPlanes : register(b3)
{
   float4 gClipPlanes[4];
};
struct Input
{
   [[vk::location(0)]] float3 position : POSITION;
   [[vk::location(1)]] float3 normal : NORMAL;
   [[vk::location(4)]] float4 color : COLOR0;
   [[vk::location(5)]] float2 uv : TEXCOORD0;
   [[vk::location(8)]] float4 row0 : TEXCOORD8;
   [[vk::location(9)]] float4 row1 : TEXCOORD9;
   [[vk::location(10)]] float4 row2 : TEXCOORD10;
   [[vk::location(11)]] float3 normalRow0 : TEXCOORD11;
   [[vk::location(12)]] float3 normalRow1 : TEXCOORD12;
   [[vk::location(13)]] float3 normalRow2 : TEXCOORD13;
};
struct Output
{
   PARAM(0) float3 normal : TEXCOORD0;
   PARAM(1) float4 color : TEXCOORD1;
   PARAM(2) float2 uv : TEXCOORD2;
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
   float4 p = float4(i.position, 1.0f);
   float4 world = float4(dot(i.row0, p), dot(i.row1, p), dot(i.row2, p), 1.0f);
   o.position = mul(gViewProjection, world);
   for (int k = 0; k < 4; ++k)
      o.clipPlaneResults[k] = dot(gClipPlanes[k], world);
   o.normal = normalize(float3(dot(i.normalRow0, i.normal), dot(i.normalRow1, i.normal), dot(i.normalRow2, i.normal)));
   o.color = i.color;
   o.uv = i.uv;
   return o;
}
#else
cbuffer RndShaderBasic : register(b8)
{
   float4 gColor;
};
#if TEXTURED
Texture2D gTexture2D : register(t0);
SamplerState gTex2DSampler : register(s0);
#endif
struct PixelInput
{
   CLIP_INPUT
   PARAM(1) float4 color : TEXCOORD1;
#if TEXTURED
   PARAM(2) float2 uv : TEXCOORD2;
#endif
};
float4 pshader(PixelInput i) : SV_Target0
{
   CLIP(i)
   float4 c = i.color * gColor;
#if TEXTURED
   float4 t = gTexture2D.Sample(gTex2DSampler, i.uv);
#if RED_AS_ALPHA
   t = float4(1.0f, 1.0f, 1.0f, t.r);
#endif
   c *= t;
#endif
#if ALPHA_CUT
   if (c.a < 0.01f) discard;
#endif
   return c;
}
#endif
