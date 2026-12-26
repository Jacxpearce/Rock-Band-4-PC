// RB4Recomp's own: what the rays of a frame found (RB4.exe's rb4/renderer/raytrace.cpp, host_shaders/rb4_rt_light.comp;
// rb4_ray_tracing), for the lit materials and engine/tiledlightsapplication.hlsl. One pixel in four has its own; a
// pixel reads the 4x4 around it that are on its surface. A bit is the same light in every tile.
#ifndef RB4_RAY_TRACED_HLSL
#define RB4_RAY_TRACED_HLSL
Texture2D<uint4> gRays : register(t60);          // xy: a bit a light; z: normal, depth slice, bit 20: no openness, openness; w: the depth
Texture2D<float4> gRayBounce : register(t61);     // the light from around
Texture2D<float4> gRayReflection : register(t62); // times its share, and the share: 0 where the ray met nothing

static uint2 sRaySeen[16];
static uint sNumRays;
static float sRayOpen;
static bool sRayNoOpen; // the rays did not look at the open space: the engine's ambient occlusion has it
static float3 sRayBounce;
static float4 sRayReflection;

// `depth`: linear, 1 the farthest. False: none of the rays is this surface's, everything seen.
bool LoadRays(uint2 p, float depth, float3 normal, float smoothness)
{
   uint2 size;
   gRays.GetDimensions(size.x, size.y);
   int2 middle = int2(p / 2);
   uint2 first = uint2(clamp(middle - 1, int2(0, 0), int2(size) - 4));
   // The nearest in depth, for a strand or an edge that has none on a surface turned as it is.
   float nearest = 0.1f * depth;
   int3 other = int3(-1, -1, 0);
   sNumRays = 0;
   sRayNoOpen = false;
   sRayOpen = 0.0f;
   sRayBounce = 0.0f;
   sRayReflection = 0.0f;
   // A mirror's picture is read sharper than a rough surface's.
   float sharp = lerp(0.05f, 0.7f, saturate((smoothness - 0.6f) * 3.0f)), weights = 0.0f;
   for (uint i = 0; i < 16; ++i)
   {
      int3 q = int3(first + uint2(i & 3, i >> 2), 0);
      uint4 r = gRays.Load(q);
      if (r.w == 0)
         continue;
      float apart = abs(asfloat(r.w) - depth);
      if (apart < nearest)
      {
         nearest = apart;
         other = q;
      }
      if (apart > 0.03f * depth)
         continue;
      float2 xz = float2(r.z & 0xff, (r.z >> 8) & 0xff) / 255.0f * 2.0f - 1.0f;
      float3 n = float3(xz.x, sqrt(saturate(1.0f - dot(xz, xz))) * (((r.z >> 19) & 1) != 0 ? 1.0f : -1.0f), xz.y);
      if (dot(n, normal) < 0.7f)
         continue;
      sRaySeen[sNumRays] = r.xy;
      sRayNoOpen = ((r.z >> 20) & 1) != 0;
      ++sNumRays;
      sRayOpen += float(r.z >> 24) / 255.0f;
      sRayBounce += gRayBounce.Load(q).rgb;
      float2 off = float2(q.xy - middle);
      float weight = exp(-sharp * dot(off, off));
      sRayReflection += weight * gRayReflection.Load(q);
      weights += weight;
   }
   if (sNumRays == 0 && other.x >= 0)
   {
      uint4 r = gRays.Load(other);
      sRaySeen[0] = r.xy;
      sRayNoOpen = ((r.z >> 20) & 1) != 0;
      sRayOpen = float(r.z >> 24) / 255.0f;
      sRayBounce = gRayBounce.Load(other).rgb;
      sRayReflection = gRayReflection.Load(other);
      sNumRays = 1;
      return true;
   }
   if (sNumRays == 0)
   {
      sRaySeen[0] = 0xffffffff;
      sRayOpen = 1.0f;
      sNumRays = 1;
      return false;
   }
   sRayOpen /= float(sNumRays);
   sRayBounce /= float(sNumRays);
   sRayReflection /= weights;
   return true;
}
// How much of a light is seen, by its number among the frame's point or spot lights (rb4_rt_light.comp has the same bits).
float RaySeen(uint id, bool spot)
{
   if (id >= (spot ? 44u : 20u))
      return 1.0f;
   uint light = spot ? 20u + id : id;
   uint sum = 0;
   for (uint i = 0; i < sNumRays; ++i)
      sum += ((light < 32 ? sRaySeen[i].x : sRaySeen[i].y) >> (light & 31)) & 1;
   return float(sum) / float(sNumRays);
}
#endif
