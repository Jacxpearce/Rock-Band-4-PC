// RB4Recomp's own version of Forge's Common.hlsl, for compiling the game's generated material shaders
// (*.sgraph_ps4ps4.hlsl, from the player's archives) for the PC. Written from what those sources use;
// the behaviour of anything that is not plain math is checked against frame dumps (NativeRenderer/PLAN.md).
#ifndef RB4_COMMON_HLSL
#define RB4_COMMON_HLSL

// Platform: the D3D-style path of the generated sources.
#define HX_PC 1
#define HX_PS4 0
#define HX_XB1 0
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

// Declarations.
#define SEMANTIC(declaration, semantic) declaration : semantic
// RB4_NO_CLIP_DISTANCE (the native materials, build_native_map.py): a plain varying, as clip distances
// clip whether or not the draw enables them; the runtime keeps the translation of a draw that does.
#if RB4_NO_CLIP_DISTANCE
#define SEMANTIC_CLIP_DISTANCE(name) float4 name : TEXCOORD15
#else
#define SEMANTIC_CLIP_DISTANCE(name) float4 name : SV_ClipDistance0
#endif
#define HX_NO_PERSPECTIVE_SEMANTIC(declaration, semantic) noperspective declaration : semantic
#define HX_POSITION SV_Position
#define HX_TARGET0 SV_Target0
#define HX_TARGET1 SV_Target1
#define HX_TARGET2 SV_Target2
#define HX_TARGET3 SV_Target3
#define HX_FRONT_FACE SV_IsFrontFace
#define HX_RENDER_TARGET_ARRAY_INDEX SV_RenderTargetArrayIndex
#define STRUCT_ZERO_INIT(type, name) type name = (type)0
#define VERTEX_FN
#define PIXEL_FN
#define STAGE_IN
#define HX_MAX_VERTEX_COUNT(count) maxvertexcount(count)
#define HX_GSINPUT_TRIANGLE triangle
#define HX_TRIANGLE_STREAM TriangleStream
#define HX_DISCARD discard

// Resources: register slots as the sources give them (the second slot is Metal's).
#define HxCBuffer cbuffer
#define HxTexture2D Texture2D
#define HxTexture3D Texture3D
#define HxTextureArray1D Texture1DArray
#define HxTextureArray2D Texture2DArray
#define HxTextureCube TextureCube
#define HxTextureArrayCube TextureCubeArray
#define HX_SAMPLER_DEF(name, slot, metal_slot) SamplerState name : register(s##slot);
#define HX_TEXTURE_DEF(type, sample_type, component_type, name, slot, metal_slot) type<sample_type> name : register(t##slot);
#define HX_BUFFER_DEF(type, name, slot, metal_slot) StructuredBuffer<type> name : register(t##slot);
#define HxNoPerspectiveFloat2 float2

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
float CalcLerpAmount(float v, float from, float to) { return saturate((v - from) / (to - from)); }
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

// Sampling.
float4 SampleTexture2D(Texture2D<float4> t, SamplerState s, float2 uv) { return t.Sample(s, uv); }
float4 SampleTexture2DBias(Texture2D<float4> t, SamplerState s, float2 uv, float bias) { return t.SampleBias(s, uv, bias); }
float4 SampleTexture2DLevel(Texture2D<float4> t, SamplerState s, float2 uv, float level) { return t.SampleLevel(s, uv, level); }
float4 SampleTextureArray1D(Texture1DArray<float4> t, SamplerState s, float slice, float u) { return t.Sample(s, float2(u, slice)); }
float4 SampleTextureArray1DLevel(Texture1DArray<float4> t, SamplerState s, float slice, float u, float level) { return t.SampleLevel(s, float2(u, slice), level); }
float4 SampleTextureArray2D(Texture2DArray<float4> t, SamplerState s, float slice, float2 uv) { return t.Sample(s, float3(uv, slice)); }
float2 GetTexture2DDimensions(Texture2D<float4> t)
{
   float w, h;
   t.GetDimensions(w, h);
   return float2(w, h);
}
float CalcMipBiasForPixelScale(float2 dimensions, float pixelsPerUnit, float scale)
{
   return log2(max(dimensions.x, dimensions.y) / max(pixelsPerUnit * scale, 1e-6f));
}

// Screen positions: interpolated without perspective, so stored as is.
float2 ProjToScreenUV(float4 position) { return position.xy / position.w * float2(0.5f, -0.5f) + 0.5f; }
float2 EncodeNoPerspective(float2 v, float w) { return v; }
float2 DecodeNoPerspective(float2 v) { return v; }

float3 ApplyFacing(float3 normal, bool isFrontFacing) { return isFrontFacing ? normal : -normal; }

// Colors: linear BT.709 into the render target's color space (the same here).
float3 TransformBT709ToTargetColorspace(float3 c) { return c; }
float CalcLuminance(float3 c) { return dot(c, float3(0.2126f, 0.7152f, 0.0722f)); }

#endif
