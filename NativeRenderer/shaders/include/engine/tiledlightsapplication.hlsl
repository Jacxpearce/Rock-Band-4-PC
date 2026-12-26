// The deferred lights. A group does a tile of 32x32 pixels: it sorts the lit ones by depth slice (each has its own list
// of lights) and lights them. Four neighbours alike enough are lit once, at their centre, and left in gLightInterpBuffer
// for tiledlightsinterpolation.hlsl; the light model is TiledFwdLightingImpl.hlsl's, diffuse and specular apart.
#include "Engine.hlsl"
#include "../TiledLights.hlsl"
#if RAY_TRACING
#include "../RayTraced.hlsl"
#endif
Texture2DArray gCookies2D : register(t0);
Texture2DArray gCookies2DRendered : register(t1);
Texture2DArray gCookiesCube : register(t2);
Texture2DArray gProbeDiffuseTextures : register(t3);
Texture2DArray gProbeSpecularTextures : register(t4);
Texture2D gAmbientOcclusion : register(t5);
Texture2DArray gFunctionTable : register(t6); // 1D: the emulator's views of 1D textures are 2D
Texture2DArray gShadowMaps : register(t7);
StructuredBuffer<CSLightPoint> gPointLights : register(t8);
StructuredBuffer<CSLightSpot> gSpotLights : register(t9);
StructuredBuffer<CSLightDirectional> gDirectionalLights : register(t10);
StructuredBuffer<CSLightProbe> gLightProbes : register(t11);
StructuredBuffer<uint> gLightIds : register(t12);
StructuredBuffer<CSLightIdRange> gLightIdRanges : register(t13);
Texture2D gSrcLightAccumBuffer : register(t14);
Texture2D gGBuffer0 : register(t15); // color, metallicity
Texture2D gGBuffer1 : register(t16); // the normal's x and z, smoothness, the sign of its y
Texture2D gLinearDepthBuffer : register(t18);
Texture2D<uint4> gStencilBuffer : register(t19); // y & 7: the environment, from 2
SamplerState gCookies2DSampler : register(s0);
SamplerState gCookies2DRenderedSampler : register(s1);
SamplerState gCookiesCubeSampler : register(s2);
SamplerState gProbeDiffuseSampler : register(s3);
SamplerState gProbeSpecularSampler : register(s4);
SamplerState gAmbientOcclusionSampler : register(s5);
SamplerState gFunctionTableSampler : register(s6);
SamplerState gShadowMapsSampler : register(s7);
RWTexture2D<float4> gDstLightAccumBuffer : register(u100);
RWTexture2D<float4> gLightInterpBuffer : register(u101);
cbuffer Camera : register(b2)
{
   float4 gCameraNearFarParams; // near, far, and w: the range
   float4 gCameraMiscParams;
   float4 gCameraViewExtents[4]; // the view's corners (xy near, zw far): top left, right, bottom
   row_major float4x4 gViewProjection;
   row_major float3x4 gCameraXfm;
};
cbuffer RndCShaderTiledLightsApplication : register(b8)
{
   float4 gDimensions; // zw: a pixel's size
   float4 gTileCounts; // xy
   float4 gNumDirectionalLights; // x
   float4 gProbeIntensityMult; // x
};
static const uint kSlices = 8;
static const uint kTile = 32;
static const uint kInterpolated = 0x80000000;
static const float kPi = 3.14159265f;
groupshared uint sCount[kSlices];
groupshared uint sFirst[kSlices];
groupshared uint sNext[kSlices];
groupshared uint sPixels[kTile * kTile]; // x, y from bit 15, kInterpolated

uint EnvironBit(uint2 p)
{
   uint environ = gStencilBuffer.Load(int3(p, 0)).y & 7;
   return environ >= 2 ? 1u << (environ - 2) : 0;
}
uint Slice(uint2 p)
{
   float depth = gCameraNearFarParams.y * gLinearDepthBuffer.Load(int3(p, 0)).x;
   return min(kSlices - 1, uint(float(kSlices) * saturate((depth - gCameraNearFarParams.x) / gCameraNearFarParams.w)));
}
void Add(uint2 p, uint slice, uint flag)
{
   uint at;
   InterlockedAdd(sNext[slice], 1u, at);
   sPixels[sFirst[slice] + at] = flag | p.y << 15 | p.x;
}
float3 DecodeNormal(float4 g)
{
   float2 xz = g.xy * 2.0f - 1.0f;
   return float3(xz.x, sqrt(saturate(1.0f - dot(xz, xz))) * (g.w * 2.0f - 1.0f), xz.y);
}
// Whether the 3x3 pixels around one are one flat surface: the 2x2 from p are lit once.
bool Flat(uint2 p)
{
   uint2 centre = p + 1;
   uint environ = EnvironBit(centre);
   if (environ == 0 || any(p + 2 >= uint2(gDimensions.xy)))
      return false;
   float scale = gCameraNearFarParams.x / gCameraNearFarParams.w;
   float inverseDepth = scale / gLinearDepthBuffer.Load(int3(centre, 0)).x;
   float3 normal = DecodeNormal(gGBuffer1.Load(int3(centre, 0)));
   bool flat = true;
   for (uint i = 0; i < 9; ++i)
   {
      uint2 q = p + uint2(i % 3, i / 3);
      if (i != 4 && (EnvironBit(q) != environ ||
                     abs(inverseDepth - scale / gLinearDepthBuffer.Load(int3(q, 0)).x) > 0.0005f ||
                     dot(normal, DecodeNormal(gGBuffer1.Load(int3(q, 0)))) < 0.8f))
         flat = false;
   }
   return flat;
}


#if RAY_TRACING
#define RAY_SEEN(id, spot) RaySeen(id, spot)
#else
#define RAY_SEEN(id, spot) 1.0f
#endif
struct Surface
{
   float3 position; // camera space
   float3 normal;
   float3 toEye;
   float3 reflected; // from the eye, off the surface
   float smoothness;
   float3 inverseF0; // 1 / f0 - 1: the specular is kept apart from f0
   float alpha;      // (1 - 0.94 * smoothness)^2
   float k;          // (2 - smoothness)^2 / 8
   float visibleEye;
   uint environ;
   float2 shadowUV;
};
struct Light
{
   float3 diffuse;
   float3 specular;
};
uint LightId(uint i)
{
   return gLightIds[i >> 1] >> ((i & 1) * 16) & 0xffff;
}
float FunctionTable(float row, float u)
{
   return gFunctionTable.SampleLevel(gFunctionTableSampler, float3(u, 0.0f, trunc(row)), 0.0f).x;
}
float InFront(CSPlane p, float3 position)
{
   return dot(float4(p.a, p.b, p.c, p.d), float4(position, 1.0f)) >= 0.0f ? 1.0f : 0.0f;
}
float Shadow(Surface s, int index)
{
   return index == -1 ? 1.0f
                      : gShadowMaps.SampleLevel(gShadowMapsSampler, float3(s.shadowUV, round(float(index))), 0.0f).x;
}
float3 Cookie2D(int index, float2 uv)
{
   float3 at = float3(uv, float(uint(index) & 0x7ff));
   if (uint(index) >> 11 != 0)
      return gCookies2DRendered.SampleLevel(gCookies2DRenderedSampler, at, 0.0f).rgb;
   return gCookies2D.SampleLevel(gCookies2DSampler, at, 0.0f).rgb;
}
// A bulb's nearest point to the reflected ray, the direction to it, and how much the bulb widens the highlight.
float3 BulbDirection(Surface s, float3 light, float radius, out float energy)
{
   float3 centre = light - s.position;
   float3 off = dot(centre, s.reflected) * s.reflected - centre;
   float distance = length(off);
   if (distance > 0.0f)
      light += off / distance * min(radius, distance);
   energy = s.alpha / saturate(radius / (2.0f * max(length(centre), 0.0001f)) + s.alpha);
   return normalize(light - s.position);
}
// `color` holds the light's falloff and its wrapped N.L.
void Shade(Surface s, float3 direction, float wrapped, float energy, int illumType, float3 color, inout Light light)
{
   float3 h = normalize(direction + s.toEye);
   float alpha2 = s.alpha * s.alpha;
   float nh = saturate(dot(s.normal, h));
   float q = nh * nh * (alpha2 - 1.0f) + 1.0f;
   float distribution = alpha2 / (kPi * q * q) * energy * energy;
   float grazing = saturate(1.0f - dot(s.toEye, h));
   float grazing2 = grazing * grazing;
   float3 fresnel = grazing * grazing2 * grazing2 * s.inverseF0 + 1.0f;
   float visibility = 0.25f / (s.visibleEye * (wrapped * (1.0f - s.k) + s.k));
   if (illumType != 1)
      light.specular += fresnel * distribution * visibility * color;
   if (illumType != 2)
      light.diffuse += color / kPi;
}
void Multiply(float amount, float3 color, inout Light light)
{
   float3 by = 1.0f + amount * (color - 1.0f);
   light.diffuse *= by;
   light.specular *= by;
}
void PointLight(Surface s, uint id, bool multiply, float seen, inout Light light)
{
   CSLightPoint l = gPointLights[id];
   if ((l.environBits & s.environ) == 0)
      return;
   float3 local = mul(l.camToLightXfm, float4(s.position, 1.0f));
   float falloff = FunctionTable(l.falloffParams.z, l.falloffParams.x * length(local) + l.falloffParams.y) *
                   seen * Shadow(s, l.shadowMapIndex) * InFront(l.clipPlaneCamSpace, s.position);
   if (falloff <= 0.0f)
      return;
   float energy;
   float3 direction = BulbDirection(s, l.posCamSpace, l.bulbRadius, energy);
   float wrapped = saturate(l.lightWrapParams.x * dot(s.normal, direction) + l.lightWrapParams.y);
   if (wrapped <= 0.0f)
      return;
   float3 color = l.color;
   if (l.cookieIndex != -1)
      color *= gCookiesCube.SampleLevel(gCookiesCubeSampler, Rb4CubeArrayCoord(local.xzy, float(l.cookieIndex)), 0.0f).rgb;
   if (multiply)
      Multiply(wrapped * falloff, color, light);
   else
      Shade(s, direction, wrapped, energy, l.illumType, color * (falloff * wrapped), light);
}
void SpotLight(Surface s, uint id, bool multiply, float seen, inout Light light)
{
   CSLightSpot l = gSpotLights[id];
   if ((l.environBits & s.environ) == 0)
      return;
   float3 local = mul(l.camToLightXfm, float4(s.position, 1.0f));
   float distance = length(local);
   float falloff = FunctionTable(l.distanceFalloffParams.z, l.distanceFalloffParams.x *
                                 max(distance - l.distanceFalloffParams.w, 0.0f) + l.distanceFalloffParams.y) *
                   FunctionTable(l.angleFalloffParams.z,
                                 l.angleFalloffParams.x * -local.z / distance + l.angleFalloffParams.y) *
                   seen * Shadow(s, (l.shadowCastContext & 2) != 0 ? l.shadowMapIndex : -1) *
                   (local.z <= -l.distanceFalloffParams.w ? 1.0f : 0.0f) * InFront(l.clipPlaneCamSpace, s.position);
   if (falloff <= 0.0f)
      return;
   float energy;
   float3 direction = BulbDirection(s, l.posCamSpace, l.bulbRadius, energy);
   float wrapped = saturate(l.lightWrapParams.x * dot(s.normal, direction) + l.lightWrapParams.y);
   if (wrapped <= 0.0f)
      return;
   float3 color = l.color;
   if (l.cookieIndex != -1)
      color *= Cookie2D(l.cookieIndex, l.cookieParams.xy / local.z * local.xy + l.cookieParams.zw);
   if (multiply)
      Multiply(wrapped * falloff, color, light);
   else
      Shade(s, direction, wrapped, energy, l.illumType, color * (falloff * wrapped), light);
}
void DirectionalLight(Surface s, uint i, inout Light light)
{
   CSLightDirectional l = gDirectionalLights[i];
   if ((l.environBits & s.environ) == 0)
      return;
   float3 color = l.color;
   if (l.cookieIndex != -1)
      color *= Cookie2D(l.cookieIndex, mul(l.camToLightXfm, float4(s.position, 1.0f)).xz * l.cookieScale + 0.5f);
   float wrapped = saturate(l.lightWrapParams.x * dot(l.directionCamSpace, s.normal) + l.lightWrapParams.y);
   Shade(s, l.directionCamSpace, wrapped, 1.0f, l.illumType, color * wrapped, light);
}
// The probes around, by their weight, in world space (the cube maps' y and z are swapped). The specular
// maps are read along the normal too, as the PS4's program does; the forward materials read theirs along the reflection.
Light Probes(Surface s, uint first, uint count)
{
   float3 normal = normalize(mul((float3x3)gCameraXfm, s.normal));
   float3 toEye = normalize(mul((float3x3)gCameraXfm, s.toEye));
   float nv = dot(normal, toEye);
   float grazing = 1.0f - lerp(0.251f * nv + 0.25f, nv, s.smoothness);
   float grazing2 = grazing * grazing;
   float3 fresnel = (abs(grazing) * grazing2 * grazing2 * s.inverseF0 + 1.0f) * (s.smoothness * (nv - 0.25f) + 0.25f);
   float mip = 5.0f - 5.0f * s.smoothness, weights = 0.0f;
   Light light = (Light)0;
   for (uint i = 0; i < count; ++i)
   {
      CSLightProbe p = gLightProbes[LightId(first + i)];
      float distance = length(mul(p.camToLightXfm, float4(s.position, 1.0f)));
      float weight = FunctionTable(p.falloffParams.z, p.falloffParams.x * distance + p.falloffParams.y);
      float a = float(int(p.indexA)), b = float(int(p.indexB));
      light.diffuse += weight *
         lerp(gProbeDiffuseTextures.SampleLevel(gProbeDiffuseSampler, Rb4CubeArrayCoord(normal.xzy, a), 0.0f).rgb,
              gProbeDiffuseTextures.SampleLevel(gProbeDiffuseSampler, Rb4CubeArrayCoord(normal.xzy, b), 0.0f).rgb,
              p.blendAmount);
      light.specular += weight * fresnel *
         lerp(gProbeSpecularTextures.SampleLevel(gProbeSpecularSampler, Rb4CubeArrayCoord(normal.xzy, a), mip).rgb,
              gProbeSpecularTextures.SampleLevel(gProbeSpecularSampler, Rb4CubeArrayCoord(normal.xzy, b), mip).rgb,
              p.blendAmount);
      weights += weight;
   }
   float scale = gProbeIntensityMult.x / max(weights, 1.0f);
   light.diffuse *= scale;
   light.specular *= scale;
   return light;
}
void LightPixel(uint entry, CSLightIdRange range)
{
   uint2 p = uint2(entry & 0x7fff, entry >> 15 & 0x7fff);
   bool interpolated = (entry & kInterpolated) != 0;
   float3 color;
   float metallicity, depth;
   float2 uv;
   Surface s;
   if (interpolated)
   {
      float4 g = 0.0f;
      s.normal = 0.0f;
      s.smoothness = 0.0f;
      depth = 0.0f;
      for (uint i = 0; i < 4; ++i)
      {
         int3 q = int3(p + uint2(i & 1, i >> 1), 0);
         float4 g1 = gGBuffer1.Load(q);
         g += 0.25f * gGBuffer0.Load(q);
         s.normal += DecodeNormal(g1);
         s.smoothness += 0.25f * g1.z;
         depth += 0.25f * gLinearDepthBuffer.Load(q).x;
      }
      s.normal = normalize(s.normal);
      color = g.rgb;
      metallicity = g.a;
      uv = gDimensions.zw * float2(p + 1);
   }
   else
   {
      float4 g = gGBuffer0.Load(int3(p, 0)), g1 = gGBuffer1.Load(int3(p, 0));
      s.normal = DecodeNormal(g1);
      s.smoothness = g1.z;
      depth = gLinearDepthBuffer.Load(int3(p, 0)).x;
      color = g.rgb;
      metallicity = g.a;
      uv = gDimensions.zw * (float2(p) + 0.5f);
   }
   float4 e = lerp(lerp(gCameraViewExtents[0], gCameraViewExtents[1], uv.x),
                   lerp(gCameraViewExtents[2], gCameraViewExtents[3], uv.x), uv.y);
   s.position = float3(lerp(e.x, e.z, depth), gCameraNearFarParams.y * depth, lerp(e.y, e.w, depth));
   s.toEye = normalize(float3(e.x - e.z, -gCameraNearFarParams.y, e.y - e.w));
   s.reflected = s.toEye - 2.0f * dot(s.normal, s.toEye) * s.normal;
   float3 f0 = metallicity * (color - 0.04f) + 0.04f;
   s.inverseF0 = 1.0f / max(f0, 0.01f) - 1.0f;
   s.environ = EnvironBit(p);
   s.shadowUV = (float2(p) + 0.5f) / gDimensions.xy;

   Light light = (Light)0;
   if (s.environ != 0)
      light = Probes(s, range.startIndex, range.numProbes);
#if RAY_TRACING
   // The light from around, by the space around and what comes off the things there; each light by its own rays.
   LoadRays(interpolated ? p + 1 : p, depth, s.normal, s.smoothness);
   if (s.environ != 0)
   {
      // A reflection takes the place of the probes', with their share of it (Probes).
      float nv = dot(s.normal, s.toEye);
      float grazing = 1.0f - lerp(0.251f * nv + 0.25f, nv, s.smoothness), grazing2 = grazing * grazing;
      float3 mirrored = (abs(grazing) * grazing2 * grazing2 * s.inverseF0 + 1.0f) * (s.smoothness * (nv - 0.25f) + 0.25f);
      light.diffuse = light.diffuse * sRayOpen + sRayBounce;
      light.specular = light.specular * (sRayOpen * (1.0f - sRayReflection.w)) + mirrored * sRayReflection.rgb;
   }
#endif

   float smoothness = saturate(s.smoothness), roughness = 1.0f - 0.94f * smoothness;
   s.alpha = roughness * roughness;
   s.k = 0.125f * (2.0f - smoothness) * (2.0f - smoothness);
   s.visibleEye = saturate(dot(s.normal, s.toEye)) * (1.0f - s.k) + s.k;
   uint first = range.startIndex + range.numProbes, i;
   for (i = 0; i < range.numLights[0]; ++i)
      PointLight(s, LightId(first + i), false, RAY_SEEN(LightId(first + i), false), light);
   first += range.numLights[0];
   for (i = 0; i < range.numLights[2]; ++i)
      SpotLight(s, LightId(first + i), false, RAY_SEEN(LightId(first + i), true), light);
   first += range.numLights[2];
   for (i = 0; i < uint(gNumDirectionalLights.x); ++i)
      DirectionalLight(s, i, light);

#if RAY_TRACING
   if (sRayNoOpen)
#endif
   {
      float open = gAmbientOcclusion.SampleLevel(gAmbientOcclusionSampler, gDimensions.zw * float2(p + 1), 0.0f).x;
      light.diffuse *= open;
      light.specular *= open;
   }
   for (i = 0; i < range.numLights[1]; ++i)
      PointLight(s, LightId(first + i), true, 1.0f, light);
   first += range.numLights[1];
   for (i = 0; i < range.numLights[3]; ++i)
      SpotLight(s, LightId(first + i), true, 1.0f, light);

   if (all((p & 1) == 0))
   {
      uint2 at = uint2(p.x, p.y >> 1);
      gLightInterpBuffer[at] = float4(light.diffuse, interpolated ? 1.0f : 0.0f);
      gLightInterpBuffer[at + uint2(1, 0)] = float4(light.specular, 0.0f);
   }
   if (!interpolated)
   {
      float3 sum = gSrcLightAccumBuffer.Load(int3(p, 0)).rgb + color * (1.0f - metallicity) * light.diffuse +
                   f0 * light.specular;
      gDstLightAccumBuffer[p] = float4(max(sum, 0.0f), 1.0f);
   }
}
[numthreads(8, 8, 1)]
void cshader(uint3 group : SV_GroupID, uint3 thread : SV_GroupThreadID, uint index : SV_GroupIndex)
{
   uint2 size = uint2(gDimensions.xy), corner = group.xy * kTile;
   uint i;
   if (index < kSlices)
      sCount[index] = 0;
   GroupMemoryBarrierWithGroupSync();

   // How many pixels each slice has. An unlit pixel is done.
   for (i = 0; i < 16; ++i)
   {
      uint2 p = corner + thread.xy + 8 * uint2(i & 3, i >> 2);
      if (any(p >= size))
         continue;
      if (EnvironBit(p) != 0)
         InterlockedAdd(sCount[Slice(p)], 1u);
      else
      {
         gDstLightAccumBuffer[p] = gSrcLightAccumBuffer.Load(int3(p, 0));
         if (all((p & 1) == 0))
            gLightInterpBuffer[uint2(p.x, p.y >> 1)] = 0.0f;
      }
   }
   GroupMemoryBarrierWithGroupSync();
   if (index == 0)
   {
      uint first = 0;
      for (i = 0; i < kSlices; ++i)
      {
         sFirst[i] = first;
         sNext[i] = 0;
         first += sCount[i];
      }
   }
   GroupMemoryBarrierWithGroupSync();

   // Their lists: a flat 2x2 is one entry.
   for (i = 0; i < 4; ++i)
   {
      uint2 p = corner + 2 * thread.xy + 16 * uint2(i & 1, i >> 1);
      if (Flat(p))
      {
         Add(p, Slice(p + 1), kInterpolated);
         continue;
      }
      for (uint k = 0; k < 4; ++k)
      {
         uint2 q = p + uint2(k & 1, k >> 1);
         if (all(q < size) && EnvironBit(q) != 0)
            Add(q, Slice(q), 0);
      }
   }
   GroupMemoryBarrierWithGroupSync();

   uint2 tiles = uint2(gTileCounts.xy);
   for (uint slice = 0; slice < kSlices; ++slice)
   {
      uint count = sNext[slice], first = sFirst[slice];
      if (index >= count)
         continue;
      CSLightIdRange range = gLightIdRanges[group.x + tiles.x * (group.y + tiles.y * slice)];
      for (i = index; i < count; i += 64)
         LightPixel(sPixels[first + i], range);
   }
}
