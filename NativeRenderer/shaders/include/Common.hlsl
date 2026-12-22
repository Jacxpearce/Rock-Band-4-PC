// RB4Recomp's own version of Forge's Common.hlsl, for compiling the game's generated material shaders
// (*.sgraph_ps4ps4.hlsl, from the player's archives) for the PC. Written from what those sources use;
// the behaviour of anything that is not plain math is checked against frame dumps (NativeRenderer/PLAN.md).
#ifndef RB4_COMMON_HLSL
#define RB4_COMMON_HLSL

// Platform: the D3D-style path of the generated sources. HX_PC and HX_XB1 stay undefined: movie.sgraph tests
// whether they exist, and the game's movies are the PS4's Y and CbCr pair.
#define HX_PS4 0
#define HX_METAL 0

// Program types and shading modes (our own numbering: only these headers and the runtime use it).
#define HX_PROGRAM_TYPE_VERTEX 1
#define HX_PROGRAM_TYPE_PIXEL 2
#define HX_PROGRAM_TYPE_GEOMETRY 3
#define HX_PROGRAM_TYPE_COMPUTE 4

#define HX_SHADING_MODE_DEPTH_ONLY 1
#define HX_SHADING_MODE_SOLID_COLOR 2
#define HX_SHADING_MODE_STANDARD 3
#define HX_SHADING_MODE_STANDARD_FOG 4
#define HX_SHADING_MODE_STANDARD_VSCAT 5
#define HX_SHADING_MODE_FWD_LIT_OPAQUE 6
#define HX_SHADING_MODE_DEFERRED_NORMALS_AND_ZFILL 7
#define HX_SHADING_MODE_DEFERRED_LIT 8
#define HX_SHADING_MODE_DEFERRED_LIT_AND_ZFILL 9
#define HX_SHADING_MODE_DEFERRED_LIT_EMISSIVE 10
#define HX_SHADING_MODE_DEFERRED_LIT_EMISSIVE_AND_ZFILL 11
#define HX_SHADING_MODE_DEFERRED_UNLIT 12
#define HX_SHADING_MODE_DEFERRED_UNLIT_AND_ZFILL 13
#define HX_SHADING_MODE_DEFERRED_DECAL_TRANSPARENT 14
#define HX_SHADING_MODE_SCENE_MASK 15
#define HX_SHADING_MODE_IMPOSTOR_MAPS 16
#define HX_SHADING_MODE_FAST_CHEAP 17
#define HX_SHADING_MODE_WIREFRAME 18
#define HX_SHADING_MODE_DEBUG_MISC 19

#define HX_LIGHTING_PATH_UNLIT 0
#define HX_LIGHTING_PATH_DEFERRED_LIT 1
#define HX_LIGHTING_PATH_DEFERRED_EMISSIVE 2
#define HX_LIGHTING_PATH_FWD_LIT_STANDARD 3
#define HX_LIGHTING_PATH_FWD_LIT_SKIN 4
#define HX_LIGHTING_PATH_FWD_LIT_HAIR 5

#ifndef HX_NUM_RT_SLICES
#define HX_NUM_RT_SLICES 1
#endif
#if (HX_NUM_RT_SLICES > 1)
#define HX_RT_SLICE_INDEX(index) (index)
#else
#define HX_RT_SLICE_INDEX(index) 0
#endif

// Declarations. A varying sits where the game's programs put it: TEXCOORDn is parameter n of the PS4 vertex program,
// whose translation a native pixel program reads (the depth passes need its exact positions). RB4_PS_CLIP_INPUT (1 or
// 0) builds a pixel program for the emulator's clip distances (NVIDIA: inject_clip_distance_attributes.cpp): they
// come first, at location 0, and a pixel behind any of their planes is discarded.
#ifndef RB4_PS_CLIP_INPUT
#define RB4_PS_CLIP_INPUT 0
#endif
#define SEMANTIC(declaration, semantic) RB4_LOCATION_##semantic declaration : semantic
// RB4_VS_CLIP_OUTPUT: where a vertex program's clip plane distances go: 1 the clip distances, 2 the emulator's location 0
// (the parameters then start at 1, as RB4_PS_CLIP_INPUT reads them), 0 a location nothing reads (the draw has them off).
#ifndef RB4_VS_CLIP_OUTPUT
#define RB4_VS_CLIP_OUTPUT 1
#endif
#if RB4_VS_CLIP_OUTPUT == 1
#define SEMANTIC_CLIP_DISTANCE(name) float4 name : SV_ClipDistance0
#elif RB4_VS_CLIP_OUTPUT == 2
#define SEMANTIC_CLIP_DISTANCE(name) [[vk::location(0)]] float4 name : TEXCOORD15
#else
#define SEMANTIC_CLIP_DISTANCE(name) [[vk::location(15)]] float4 name : TEXCOORD15
#endif
#define HX_NO_PERSPECTIVE_SEMANTIC(declaration, semantic) RB4_LOCATION_##semantic declaration : semantic
#if RB4_PS_CLIP_INPUT || RB4_VS_CLIP_OUTPUT == 2
#define RB4_LOCATION(n) [[vk::location(n + 1)]]
#else
#define RB4_LOCATION(n) [[vk::location(n)]]
#endif
#define RB4_LOCATION_TEXCOORD0 RB4_LOCATION(0)
#define RB4_LOCATION_TEXCOORD1 RB4_LOCATION(1)
#define RB4_LOCATION_TEXCOORD2 RB4_LOCATION(2)
#define RB4_LOCATION_TEXCOORD3 RB4_LOCATION(3)
#define RB4_LOCATION_TEXCOORD4 RB4_LOCATION(4)
#define RB4_LOCATION_TEXCOORD5 RB4_LOCATION(5)
#define RB4_LOCATION_TEXCOORD6 RB4_LOCATION(6)
#define RB4_LOCATION_TEXCOORD7 RB4_LOCATION(7)
#define RB4_LOCATION_TEXCOORD8 RB4_LOCATION(8)
#define RB4_LOCATION_TEXCOORD9 RB4_LOCATION(9)
// glslang expands a semantic before pasting it: the system values below by their SV_ names.
#define RB4_LOCATION_SV_Position
#define RB4_LOCATION_SV_IsFrontFace
#define RB4_LOCATION_SV_RenderTargetArrayIndex
#define RB4_LOCATION_SV_Target0
#define RB4_LOCATION_SV_Target1
#define RB4_LOCATION_SV_Target2
#define RB4_LOCATION_SV_Target3
#define HX_POSITION SV_Position
#define HX_TARGET0 SV_Target0
#define HX_TARGET1 SV_Target1
#define HX_TARGET2 SV_Target2
#define HX_TARGET3 SV_Target3
#define HX_FRONT_FACE SV_IsFrontFace
#define HX_RENDER_TARGET_ARRAY_INDEX SV_RenderTargetArrayIndex
#define STRUCT_ZERO_INIT(type, name) type name = (type)0; RB4_ZERO_INIT_##type
#define RB4_ZERO_INIT_VsOutput
#define RB4_ZERO_INIT_DebugParams
#define VERTEX_FN
#define PIXEL_FN
#if RB4_PS_CLIP_INPUT
#define STAGE_IN , [[vk::location(0)]] float4 rb4ClipDistances : RB4_CLIP_DISTANCES
#define RB4_ZERO_INIT_PsOutput if (any(rb4ClipDistances < 0.0f)) discard;
#else
#define STAGE_IN
#define RB4_ZERO_INIT_PsOutput
#endif
#define HX_MAX_VERTEX_COUNT(count) maxvertexcount(count)
#define HX_GSINPUT_TRIANGLE triangle
#define HX_TRIANGLE_STREAM TriangleStream
#define HX_DISCARD discard

// Resources: register slots as the sources give them (the second slot is Metal's).
#define HxCBuffer cbuffer
#define HxTexture2D Texture2D
#define HxTexture3D Texture3D
// The emulator draws 1D images as 2D ones of height 1 (its view types), so they are declared as 2D here.
#define HxTextureArray1D Texture2DArray
#define HxTextureArray2D Texture2DArray
// Cube maps are drawn as 2D arrays, 6 faces a cube (shadPS4): TiledFwdLightingImpl.hlsl does the cube math.
#define HxTextureCube Texture2DArray
#define HxTextureArrayCube Texture2DArray
#define HX_SAMPLER_DEF(name, slot, metal_slot) SamplerState name : register(s##slot);
#define HX_TEXTURE_DEF(type, sample_type, component_type, name, slot, metal_slot) type<sample_type> name : register(t##slot);
#define HX_BUFFER_DEF(type, name, slot, metal_slot) StructuredBuffer<type> name : register(t##slot);

// The constant buffers' function parameters (Metal's): none here, the buffers are global.
#define HX_USE_CBUFFER_Scene
#define HX_USE_CBUFFER_Camera
#define HX_USE_CBUFFER_ClipPlanes
#define HX_USE_CBUFFER_Skeleton
#define HX_USE_CBUFFER_RenderTarget
#define HX_USE_CBUFFER_MiscDrawState
#define HX_USE_CBUFFER_Debug

static const float kPi = 3.14159265f;
static const float kTwoPi = 6.28318531f;

// The engine's constant buffers, with the slots and offsets of the game's compiled shaders (inspect_materials.py
// reads them from their reflection). Matrices are stored by rows, each a float4 (translation in .w).
cbuffer Scene : register(b0)
{
   float4 gTime : packoffset(c0);
   float gSmoothnessDecay : packoffset(c1.x);
   row_major float3x4 gSGraphTransInfos[4] : packoffset(c2);
   float4 gSceneGlobalFloats[1] : packoffset(c14);
   float4 gSceneGlobalColors[4] : packoffset(c15);
   float3 gTiledLightingParams : packoffset(c19);
   float3 gFogParams : packoffset(c20);
   float3 gVolumetricParams0 : packoffset(c21);
   float2 gVolumetricParams1 : packoffset(c22);
};

cbuffer RenderTarget : register(b1)
{
   float2 gTargetDimensions : packoffset(c0);
};

cbuffer MiscDrawState : register(b5)
{
   float gEnvironIndex : packoffset(c0.x);
   float4 gSolidColor : packoffset(c1);
};

cbuffer OcclusionQuery : register(b6)
{
   float2 gOcclusionQueryCoverageParams : packoffset(c0);
};

// Values.
float2 MakeFloat2(float v) { return float2(v, v); }
float2 MakeFloat2(float2 v) { return v; }
float2 MakeFloat2(float3 v) { return v.xy; }
float2 MakeFloat2(float4 v) { return v.xy; }
float3 MakeFloat3(float v) { return float3(v, v, v); }
float3 MakeFloat3(float2 v) { return float3(v, 0.0f); }
float3 MakeFloat3(float3 v) { return v; }
float3 MakeFloat3(float4 v) { return v.xyz; }
float4 MakeFloat4(float v) { return float4(v, v, v, v); }
float4 MakeFloat4(float2 v) { return float4(v, 0.0f, 1.0f); }
float4 MakeFloat4(float3 v) { return float4(v, 1.0f); }
float4 MakeFloat4(float4 v) { return v; }

// The PS4's order of operations: equal edges give 0 (a saturated NaN) unless the ramp is infinite. ftue_mask
// depends on it. saturate is a NaN-safe clamp (UseNumberMinMax in native_materials_source.cpp).
float SmoothstepPs4(float a, float b, float v)
{
   float r = 1.0f / (b - a);
   float t = saturate(v * r - a * r);
   return t * t * (3.0f - 2.0f * t);
}
float2 SmoothstepPs4(float2 a, float2 b, float2 v) { return float2(SmoothstepPs4(a.x, b.x, v.x), SmoothstepPs4(a.y, b.y, v.y)); }
float3 SmoothstepPs4(float3 a, float3 b, float3 v) { return float3(SmoothstepPs4(a.xy, b.xy, v.xy), SmoothstepPs4(a.z, b.z, v.z)); }
float4 SmoothstepPs4(float4 a, float4 b, float4 v) { return float4(SmoothstepPs4(a.xy, b.xy, v.xy), SmoothstepPs4(a.zw, b.zw, v.zw)); }
#define smoothstep SmoothstepPs4

float OneMinus(float v) { return 1.0f - v; }
float2 OneMinus(float2 v) { return 1.0f - v; }
float3 OneMinus(float3 v) { return 1.0f - v; }
float4 OneMinus(float4 v) { return 1.0f - v; }

// [-1, 1] to [0, 1] and back.
float Narrow(float v) { return v * 0.5f + 0.5f; }
float2 Narrow(float2 v) { return v * 0.5f + 0.5f; }
float3 Narrow(float3 v) { return v * 0.5f + 0.5f; }
float4 Narrow(float4 v) { return v * 0.5f + 0.5f; }
float Expand(float v) { return v * 2.0f - 1.0f; }
float2 Expand(float2 v) { return v * 2.0f - 1.0f; }
float3 Expand(float3 v) { return v * 2.0f - 1.0f; }
float4 Expand(float4 v) { return v * 2.0f - 1.0f; }

float RemapRange(float v, float inMin, float inMax, float outMin, float outMax)
{
   return outMin + (v - inMin) * (outMax - outMin) / (inMax - inMin);
}
float2 RemapRange(float2 v, float inMin, float inMax, float outMin, float outMax)
{
   return outMin + (v - inMin) * (outMax - outMin) / (inMax - inMin);
}
float3 RemapRange(float3 v, float inMin, float inMax, float outMin, float outMax)
{
   return outMin + (v - inMin) * (outMax - outMin) / (inMax - inMin);
}
float4 RemapRange(float4 v, float inMin, float inMax, float outMin, float outMax)
{
   return outMin + (v - inMin) * (outMax - outMin) / (inMax - inMin);
}
float CalcLerpAmount(float from, float to, float v) { return (v - from) / (to - from); }  // not clamped (skin_config)
bool NearlyEqual(float a, float b, float epsilon) { return abs(a - b) <= epsilon; }
bool WithinRange(float v, float2 range) { return v >= range.x && v <= range.y; }
float3 Reject(float3 v, float3 axis) { return v - axis * dot(v, axis); }

// Transforms: column vectors (translation in the rows' .w), as the game's matrices are stored.
float4 Transform(float3 p, float4x4 m) { return mul(m, float4(p, 1.0f)); }
float3 Transform(float3 p, float3x4 m) { return mul(m, float4(p, 1.0f)); }
float3 Transform(float3 v, float3x3 m) { return mul(m, v); }
float3 Rotate(float3 v, float3x4 m) { return mul((float3x3)m, v); }
float3 Rotate(float3 v, float3x3 m) { return mul(m, v); }
float3 GetTransformPos(float3x4 m) { return float3(m[0].w, m[1].w, m[2].w); }
float3 GetTransformBasisX(float3x4 m) { return float3(m[0].x, m[1].x, m[2].x); }
float3 GetTransformBasisY(float3x4 m) { return float3(m[0].y, m[1].y, m[2].y); }
float3 GetTransformBasisZ(float3x4 m) { return float3(m[0].z, m[1].z, m[2].z); }

// Sampling. Macros, not functions: glslang copies a texture or sampler argument into a local variable, which
// Vulkan does not allow (without SPIRV-Tools' legalization, which the build does not have).
#define SampleTexture2D(t, s, uv) ((t).Sample((s), (uv)))
#define SampleTexture2DBias(t, s, uv, bias) ((t).SampleBias((s), (uv), (bias)))
#define SampleTexture2DLevel(t, s, uv, level) ((t).SampleLevel((s), (uv), (level)))
#define SampleTextureArray1D(t, s, slice, u) ((t).Sample((s), float3((u), 0.0f, (slice))))
#define SampleTextureArray1DLevel(t, s, slice, u, level) ((t).SampleLevel((s), float3((u), 0.0f, (slice)), (level)))
#define SampleTextureArray2D(t, s, slice, uv) ((t).Sample((s), float3((uv), (slice))))
// A texture's size: GetDimensions is a statement, and a function taking the texture would hold it in a local variable,
// which Vulkan does not allow. compile_materials.py's prepare() writes one Rb4TextureDimensions_<texture>() a texture.
#define GetTexture2DDimensions(t) Rb4TextureDimensions_##t()
float CalcMipBiasForPixelScale(float2 dimensions, float pixelsPerUnit, float scale)
{
   // skin_config's PS4 program: the scale over the texel's size, averaged over both axes.
   return log2(scale / (pixelsPerUnit * (1.0f / dimensions.x + 1.0f / dimensions.y) * 0.5f));
}

// Screen positions, as the PS4 programs pass them: times w, with w, interpolated with perspective and divided after.
#define HxNoPerspectiveFloat2 float3
float2 ProjToScreenUV(float4 position) { return position.xy / position.w * float2(0.5f, -0.5f) + 0.5f; }
float3 EncodeNoPerspective(float2 v, float w) { return float3(v * w, w); }
float2 DecodeNoPerspective(float3 v) { return v.xy / v.z; }

float3 ApplyFacing(float3 normal, bool isFrontFacing) { return isFrontFacing ? normal : -normal; }

// Colors: linear BT.709 into the render target's color space (the same here).
float3 TransformBT709ToTargetColorspace(float3 c) { return c; }
float CalcLuminance(float3 c) { return dot(c, float3(0.3f, 0.59f, 0.11f)); }

#endif
