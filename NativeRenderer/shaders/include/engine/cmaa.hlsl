// Conservative morphological antialiasing (the method Intel published), used up to 1920x1080. Four passes, one PASS each:
//   0 finds the edges, 1 keeps those that stand out from their surroundings, 2 gives every pixel all four of its sides,
//   3 smooths the corners and, along the Z shapes a slanted line makes, the whole line.
// FXAA (rb4_antialiasing = "fxaa"): the same four passes give FXAA instead, cheaper and softer: 0 copies the picture, 1 and
// 2 do nothing, 3 filters it.
// Sides of a pixel: 1 right, 2 bottom, 4 left, 8 top. Passes 0 and 1 only know right and bottom.
#include "Engine.hlsl"
#ifndef PASS
#define PASS 0
#endif

#if FXAA && PASS == 0
Texture2D<float4> gSourceBuffer : register(t0);
RWTexture2D<float4> gOutputColorBuffer : register(u101);
[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   for (uint n = 0; n < 4; ++n)
   {
      int2 p = int2(id.xy) * 2 + int2(n & 1, n >> 1);
      gOutputColorBuffer[p] = gSourceBuffer.Load(int3(p, 0));
   }
}

#elif FXAA && PASS < 3
[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID) {}

#elif FXAA
cbuffer RndCShaderCMAAFinalProcess : register(b8)
{
   float2 gTargetSizeInv;
};
Texture2D gInputColor : register(t0);
SamplerState gInputColorSampler : register(s0);
RWTexture2D<float4> gOutputBuffer : register(u100);

float4 At(float2 uv) { return gInputColor.SampleLevel(gInputColorSampler, uv, 0.0f); }
// As the eye has it: the picture is linear here.
float Brightness(float3 c) { return sqrt(dot(saturate(c), float3(0.2126f, 0.7152f, 0.0722f))); }

// fxaa.hlsl's, as the engine's own FXAA.
float4 Filtered(int2 p)
{
   float2 uv = (float2(p) + 0.5f) * gTargetSizeInv, half = 0.5f * gTargetSizeInv;
   float nw = Brightness(At(uv - half).rgb), ne = Brightness(At(uv + float2(half.x, -half.y)).rgb) + 1.0f / 384.0f;
   float sw = Brightness(At(uv + float2(-half.x, half.y)).rgb), se = Brightness(At(uv + half).rgb);
   float4 c = gInputColor.Load(int3(p, 0));
   float m = Brightness(c.rgb);
   float low = min(min(nw, ne), min(sw, se)), high = max(max(nw, ne), max(sw, se));
   if (max(high, m) - min(low, m) >= max(0.05f, 0.125f * high))
   {
      float2 along = float2(sw - ne + (se - nw), sw - ne - (se - nw));
      along /= max(length(along), 0.00001f);
      float2 far = clamp(along / (8.0f * max(min(abs(along.x), abs(along.y)), 0.00001f)), -2.0f, 2.0f) * 2.0f * gTargetSizeInv;
      float2 near = along * half;
      float3 two = At(uv + near).rgb + At(uv - near).rgb;
      float3 four = 0.25f * (two + At(uv + far).rgb + At(uv - far).rgb);
      float l = Brightness(four);
      c.rgb = l < low || l > high ? 0.5f * two : four;
   }
   return c;
}

[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   for (uint n = 0; n < 4; ++n)
   {
      int2 p = int2(id.xy) * 2 + int2(n & 1, n >> 1);
      gOutputBuffer[p] = Filtered(p);
   }
}

#elif PASS == 0
cbuffer RndCShaderCMAAEdgeDetect : register(b8)
{
   float gEdgeThreshold;
};
Texture2D<float4> gSourceBuffer : register(t0);
RWTexture2D<uint4> gOutputEdgesBuffer : register(u100);
RWTexture2D<float4> gOutputColorBuffer : register(u101);

float Edge(float4 a, float4 b) { return saturate(dot(abs(a.rgb - b.rgb), float3(0.2126f, 0.7152f, 0.0722f)) - gEdgeThreshold); }
uint Pack(float right, float bottom) { return uint(bottom * 15.0f + 0.99f) << 4 | uint(right * 15.0f + 0.99f); }

// One thread per 2x2 pixels; the four pixels' edges share one texel, four bits an edge.
[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   int2 p = int2(id.xy) * 2;
   float4 c00 = gSourceBuffer.Load(int3(p, 0)), c10 = gSourceBuffer.Load(int3(p + int2(1, 0), 0));
   float4 c01 = gSourceBuffer.Load(int3(p + int2(0, 1), 0)), c11 = gSourceBuffer.Load(int3(p + int2(1, 1), 0));
   float4 c20 = gSourceBuffer.Load(int3(p + int2(2, 0), 0)), c21 = gSourceBuffer.Load(int3(p + int2(2, 1), 0));
   float4 c02 = gSourceBuffer.Load(int3(p + int2(0, 2), 0)), c12 = gSourceBuffer.Load(int3(p + int2(1, 2), 0));
   float4 right = float4(Edge(c00, c10), Edge(c10, c20), Edge(c01, c11), Edge(c11, c21));
   float4 bottom = float4(Edge(c00, c01), Edge(c10, c11), Edge(c01, c02), Edge(c11, c12));
   uint4 edges = uint4(Pack(right.x, bottom.x), Pack(right.y, bottom.y), Pack(right.z, bottom.z), Pack(right.w, bottom.w));
   if (any(edges != 0))
   {
      // The colours the last pass will read, only where there is an edge.
      if (right.x + bottom.x != 0.0f) gOutputColorBuffer[p] = c00;
      if (right.x + right.y + bottom.y != 0.0f) gOutputColorBuffer[p + int2(1, 0)] = c10;
      if (right.y != 0.0f) gOutputColorBuffer[p + int2(2, 0)] = c20;
      if (bottom.x + right.z + bottom.z != 0.0f) gOutputColorBuffer[p + int2(0, 1)] = c01;
      if (bottom.z != 0.0f) gOutputColorBuffer[p + int2(0, 2)] = c02;
      if (bottom.y + right.z + right.w + bottom.w != 0.0f) gOutputColorBuffer[p + int2(1, 1)] = c11;
      if (right.w != 0.0f) gOutputColorBuffer[p + int2(2, 1)] = c21;
      if (bottom.w != 0.0f) gOutputColorBuffer[p + int2(1, 2)] = c12;
   }
   gOutputEdgesBuffer[id.xy] = edges;
}

#elif PASS == 1
cbuffer RndCShaderCMAAEdgePrune : register(b8)
{
   float gNonDominantEdgeThreshold;
};
Texture2D<uint4> gSourceEdges : register(t0);
RWTexture2D<float4> gOutputEdges : register(u100);

// The twelve edges around a pixel: those of itself and its four neighbours, the one above-right and the one below-left.
void Prune(int2 pixel, uint own, uint right, uint below, uint left, uint above, uint aboveRight, uint belowLeft)
{
   if (own == 0) return;
   uint4 r = uint4(own, right, below, left) & 15, b = uint4(own, right, below, left) >> 4;
   uint4 rest = uint4(above & 15, above >> 4, aboveRight >> 4, belowLeft & 15);
   uint4 most = max(max(r, b), rest);
   float highest = max(max(most.x, most.y), max(most.z, most.w)) * (1.0f / 15.0f);
   uint4 sums = r + b + rest;
   float mean = (sums.x + sums.y + sums.z + sums.w) * (1.0f / 180.0f);
   float least = mean * (1.0f - gNonDominantEdgeThreshold) + highest * gNonDominantEdgeThreshold;
   uint kept = (r.x * (1.0f / 15.0f) >= least ? 1 : 0) | (b.x * (1.0f / 15.0f) >= least ? 2 : 0);
   // 128 marks an edge as this frame's: the next pass takes anything less for a leftover of the frame before.
   if (kept != 0) gOutputEdges[pixel] = (128 | kept) / 255.0f;
}

[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   int2 q = int2(id.xy);
   uint4 e = gSourceEdges.Load(int3(q, 0));
   if (all(e == 0)) return;
   uint4 above = 0, left = 0, right = 0, below = 0;
   if (q.y > 0) above = gSourceEdges.Load(int3(q - int2(0, 1), 0));
   if (q.x > 0) left = gSourceEdges.Load(int3(q - int2(1, 0), 0));
   right = gSourceEdges.Load(int3(q + int2(1, 0), 0));
   below = gSourceEdges.Load(int3(q + int2(0, 1), 0));
   uint aboveRight = 0, belowLeft = 0;
   if (q.y > 0) aboveRight = gSourceEdges.Load(int3(q + int2(1, -1), 0)).z;
   if (q.x > 0) belowLeft = gSourceEdges.Load(int3(q + int2(-1, 1), 0)).y;
   int2 p = q * 2;
   Prune(p, e.x, e.y, e.z, left.y, above.z, above.w, left.w);
   Prune(p + int2(1, 0), e.y, right.x, e.w, e.x, above.w, aboveRight, e.z);
   Prune(p + int2(0, 1), e.z, e.w, below.x, left.w, e.x, e.y, belowLeft);
   Prune(p + int2(1, 1), e.w, right.z, below.y, e.z, e.y, right.x, below.x);
}

#elif PASS == 2
cbuffer RndCShaderCMAAShapeFit : register(b8)
{
   float2 gTargetSizeInv;
};
Texture2D gInputEdges : register(t0);
SamplerState gInputEdgesSampler : register(s0);
RWTexture2D<float4> gOutputEdges : register(u101);

// Without the 128 there is nothing left.
uint4 Fresh(float4 v) { return uint4(max(v * 255.0f - 127.5f, 0.0f)); }
uint Sides(uint own, uint left, uint above) { return own | (left & 1) << 2 | (above & 2) << 2; }

[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   int2 p = int2(id.xy) * 2;
   float2 uv = p * gTargetSizeInv;
   uint4 lower = Fresh(gInputEdges.GatherRed(gInputEdgesSampler, uv + float2(0.0f, gTargetSizeInv.y)));   // (-1..0, 0..1)
   uint4 upper = Fresh(gInputEdges.GatherRed(gInputEdgesSampler, uv + float2(gTargetSizeInv.x, 0.0f)));   // (0..1, -1..0)
   uint last = Fresh(gInputEdges.Load(int3(p + int2(1, 1), 0)).rrrr).x;
   uint e00 = upper.x, e01 = lower.y, e10 = upper.y;
   gOutputEdges[p] = Sides(e00, lower.w, upper.w) / 255.0f;
   gOutputEdges[p + int2(1, 0)] = Sides(e10, e00, upper.z) / 255.0f;
   gOutputEdges[p + int2(0, 1)] = Sides(e01, lower.x, e00) / 255.0f;
   gOutputEdges[p + int2(1, 1)] = Sides(last, e01, e10) / 255.0f;
}

#else
cbuffer RndCShaderCMAAFinalProcess : register(b8)
{
   float2 gTargetSizeInv;
};
Texture2D gInputColor : register(t0);
SamplerState gInputColorSampler : register(s0);
Texture2D gInputEdges : register(t1);
RWTexture2D<float4> gOutputBuffer : register(u100);

static const uint kLongest = 64;

uint Sides(int2 p)
{
   int2 size = int2(1.0f / gTargetSizeInv + 0.5f);
   return any(p < 0) || any(p >= size) ? 0 : uint(gInputEdges.Load(int3(p, 0)).r * 255.5f);
}
uint SidesClamped(int2 p) { return Sides(clamp(p, 0, int2(1.0f / gTargetSizeInv + 0.5f) - 1)); }

// The sides of a pixel turned a quarter, so that a line going up reads like one going right.
uint Turned(uint s, bool level) { return level ? s : s >> 3 | (s << 1 & 14); }

// A Z shape: the pixel's own corner and its neighbour's opposite one, with the line going on at either end.
// 0 none, 1 stepping down to the right, 2 stepping up.
uint ShapeAt(int2 p, uint own, bool level)
{
   int2 ahead = level ? int2(1, 0) : int2(0, -1);
   uint e = Turned(own, level), next = Turned(SidesClamped(p + ahead), level);
   bool up = e == 3 && (next & 11) == 8, down = e == 9 && (next & 11) == 2;
   if (!up && !down) return 0;
   uint before = Turned(SidesClamped(p - ahead), level), after = Turned(Sides(p + ahead * 2), level);
   uint before1 = up ? 2 : 8, after1 = up ? 8 : 2;
   return (before & before1) != 0 || (after & after1) != 0 ? (up ? 2 : 1) : 0;
}

void SmoothLine(int2 p, bool level, bool up)
{
   int2 ahead = level ? int2(1, 0) : int2(0, -1);
   uint behindSide = up ? 2 : 8, aheadSide = up ? 8 : 2;
   uint back = kLongest, front = kLongest;
   for (uint i = 1; i < kLongest; ++i)
   {
      bool backEnds = (Turned(Sides(p - ahead * int(i)), level) & (behindSide | 1)) != behindSide;
      bool frontEnds = (Turned(Sides(p + ahead * int(i + 1)), level) & (aheadSide | 4)) != aheadSide;
      if (backEnds || frontEnds)
      {
         back = i + (backEnds ? 0 : 1);
         front = i + (frontEnds ? 0 : 1);
         break;
      }
   }
   int first = 1 - int((back + 1) >> 1), last = int((front + 1) >> 1);
   float backOdd = 0.15f * float(back & 1), frontOdd = 0.15f * float(front & 1);
   float scale = 1.0f / (float(last - first) - backOdd - frontOdd + 1.0f);
   float2 across = level ? float2(0.0f, -1.0f) : float2(-1.0f, 0.0f);
   for (int j = first; j <= last; ++j)
   {
      float k = saturate((float(j) - backOdd - float(first) + 0.5f) * scale) - (j > 0 ? 1.0f : 0.0f);
      int2 at = p + ahead * j;
      float2 uv = (float2(at) + across * (up ? -k : k) + 0.5f) * gTargetSizeInv;
      gOutputBuffer[at] = gInputColor.SampleLevel(gInputColorSampler, uv, 0.0f);
   }
}

[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   int3 lines[4];
   uint count = 0;
   for (uint n = 0; n < 4; ++n)
   {
      int2 p = int2(id.xy) * 2 + int2(n & 1, n >> 1);
      uint own = Sides(p);
      uint sides = countbits(own & 15);
      if (sides < 2) continue;
      bool facing = (own & 5) == 5 || (own & 10) == 10;
      float amount = sides == 4 ? 0.05f : sides == 3 ? 0.11f : facing ? 0.0f : 0.08f;
      if (amount == 0.0f) continue;

      float3 sum = 0.0f;
      if (own & 4) sum += amount * gInputColor.Load(int3(p - int2(1, 0), 0)).rgb;
      if (own & 8) sum += amount * gInputColor.Load(int3(p - int2(0, 1), 0)).rgb;
      if (own & 1) sum += amount * gInputColor.Load(int3(p + int2(1, 0), 0)).rgb;
      if (own & 2) sum += amount * gInputColor.Load(int3(p + int2(0, 1), 0)).rgb;
      float weight = amount * sides;
      float4 c = gInputColor.Load(int3(p, 0));
      c.rgb += (sum / (weight + 0.0001f) - c.rgb) * (1.0f - 1.0f / (1.0f + weight));
      gOutputBuffer[p] = c;
      if (sides != 2) continue;

      uint right = SidesClamped(p + int2(1, 0)), top = SidesClamped(p - int2(0, 1));
      bool canLevel = (own == 3 && (right & 9) == 8) || (own == 9 && (right & 3) == 2);
      bool canUpright = (own == 12 && (top & 9) == 1) || (own == 9 && (top & 12) == 4);
      // Both ways only for a right-top corner: the level one if the line comes in from the left.
      if (canLevel && canUpright) canLevel = (SidesClamped(p - int2(1, 0)) & 8) != 0;
      if (!canLevel && !canUpright) continue;
      uint shape = ShapeAt(p, own, canLevel);
      if (shape != 0) lines[count++] = int3(p, (canLevel ? 1 : 0) | (shape == 2 ? 2 : 0));
   }
   for (uint k = 0; k < count; ++k) SmoothLine(lines[k].xy, (lines[k].z & 1) != 0, (lines[k].z & 2) != 0);
}
#endif
