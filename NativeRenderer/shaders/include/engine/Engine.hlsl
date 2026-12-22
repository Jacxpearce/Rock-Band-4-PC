// RB4Recomp's own versions of the engine's built-in shaders: each file is written to give what the game's program of
// the same name gives (its constants' names and offsets are its reflection's). map.txt says which program each
// variant stands in for. Checked against the PS4 programs in _research/gcn_tools (dt.cpp).
#ifndef RB4_ENGINE_HLSL
#define RB4_ENGINE_HLSL

// Where a vertex program's clip distances go and where the parameters start: as include/Common.hlsl.
#ifndef RB4_VS_CLIP_OUTPUT
#define RB4_VS_CLIP_OUTPUT 1
#endif
#ifndef RB4_PS_CLIP_INPUT
#define RB4_PS_CLIP_INPUT 0
#endif
#if RB4_PS_CLIP_INPUT || RB4_VS_CLIP_OUTPUT == 2
#define PARAM(n) [[vk::location(n + 1)]]
#else
#define PARAM(n) [[vk::location(n)]]
#endif
#if RB4_PS_CLIP_INPUT
#define CLIP_INPUT [[vk::location(0)]] float4 clipDistances : TEXCOORD15;
#define CLIP(i) if (any(i.clipDistances < 0.0f)) discard;
#else
#define CLIP_INPUT
#define CLIP(i)
#endif

float Luminance(float3 c) { return dot(c, float3(0.3f, 0.59f, 0.11f)); }

struct FullscreenInput
{
   CLIP_INPUT
   PARAM(0) float2 uv : TEXCOORD0;
};
#endif
