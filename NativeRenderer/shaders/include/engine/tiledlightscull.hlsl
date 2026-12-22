// Which lights reach which 32x32 tile, in each of its 8 depth slices: what tiledlightsapplication.hlsl and the forward
// materials light with. A group does 4x2 tiles with 8 threads each, which first share the lights out to find the
// tile's own (sTileLights), then each find one slice's among those.
#include "Engine.hlsl"
#include "../TiledLights.hlsl"
StructuredBuffer<CSLightPoint> gPointLights : register(t0); // the lights that add, then the ones that multiply
StructuredBuffer<CSLightSpot> gSpotLights : register(t1);
StructuredBuffer<CSLightProbe> gLightProbes : register(t2);
Texture2D gTiledDepthRangeBuffer : register(t4); // calcdepthrange.hlsl's
Texture2D gSceneMask : register(t6);             // 1: nothing to light in the tile
RWStructuredBuffer<uint> gLightIdsCount : register(u100);
RWStructuredBuffer<uint> gLightIds : register(u101); // two to an element
RWStructuredBuffer<uint> gScratchLightIds : register(u102);
RWStructuredBuffer<CSLightIdRange> gLightIdRanges : register(u103);
cbuffer RndCShaderTiledLightsCull : register(b8)
{
   float4 gDimensions; // zw: a pixel's size
   float4 gMonoDimensions;
   float4 gTileCounts;     // xy
   float4 gNumPosLights;   // point, spot
   float4 gNumNegLights;   // point, spot
   float4 gNumProbes;      // x
   float4 gNumSliceZeroPosLights;
   float4 gNumSliceZeroNegLights;
   float4 gNumSliceZeroProbes;
   float4 gCamDir;
   float4 gCamNearFarParams;
   float4 gCamDepthRangeParams; // xy: from linear depth to the way from the near to the far corners
   float4 gFrustumCorners[8];   // near, then far: top left, right, bottom left, right
   float4 gFrustumWidths;
};
static const uint kSlices = 8;
static const uint kMaxLights = 256; // of a tile, and of a slice
groupshared uint sCount[8];
groupshared uint sTileLights[8 * kMaxLights];

// A frustum's part between two depths, as separating axis tests take it. Its edges are rays: from a corner on.
struct Frustum
{
   float3 corners[8];
   float4 planes[4]; // inwards, and the distance
   uint numPlanes;
   float3 edges[8];
   float3 edgeStarts[8];
   uint numEdges;
};
// A tile's corner lines, from the near to the far plane, in a ring.
struct TileLines
{
   float3 nearCorners[4];
   float3 farCorners[4];
};
TileLines GetTileLines(uint2 tile)
{
   float2 low = gDimensions.zw * float2(tile * 32), high = saturate(gDimensions.zw * float2(tile * 32 + 32));
   TileLines lines;
   for (uint i = 0; i < 4; ++i)
   {
      float2 uv = float2(i == 0 || i == 1 ? high.x : low.x, i == 0 || i == 3 ? high.y : low.y);
      lines.nearCorners[i] = lerp(lerp(gFrustumCorners[0].xyz, gFrustumCorners[1].xyz, uv.x),
                                  lerp(gFrustumCorners[2].xyz, gFrustumCorners[3].xyz, uv.x), uv.y);
      lines.farCorners[i] = lerp(lerp(gFrustumCorners[4].xyz, gFrustumCorners[5].xyz, uv.x),
                                 lerp(gFrustumCorners[6].xyz, gFrustumCorners[7].xyz, uv.x), uv.y);
   }
   return lines;
}
// The whole tile, to its farthest pixel: its sides, and the edges along them.
Frustum TileFrustum(TileLines lines, float end)
{
   Frustum f = (Frustum)0;
   uint i;
   for (i = 0; i < 4; ++i)
   {
      f.corners[i] = lines.nearCorners[i];
      f.corners[i + 4] = lerp(lines.nearCorners[i], lines.farCorners[i], end);
      f.edges[i] = normalize(f.corners[i] - f.corners[i + 4]);
      f.edgeStarts[i] = f.corners[i + 4];
   }
   for (i = 0; i < 4; ++i)
   {
      float3 normal = normalize(cross(f.edges[i], normalize(f.corners[(i + 1) & 3] - f.corners[i])));
      f.planes[i] = float4(normal, dot(f.corners[i], normal));
   }
   f.numPlanes = 4;
   f.numEdges = 4;
   return f;
}
// One slice of it: its two ends, and the edges around them (the sides have been tested).
Frustum SliceFrustum(TileLines lines, float start, float end)
{
   Frustum f = (Frustum)0;
   uint i;
   for (i = 0; i < 4; ++i)
   {
      f.corners[i] = lerp(lines.nearCorners[i], lines.farCorners[i], start);
      f.corners[i + 4] = lerp(lines.nearCorners[i], lines.farCorners[i], end);
   }
   for (i = 0; i < 8; ++i)
   {
      f.edges[i] = normalize(f.corners[(i & 4) | ((i + 1) & 3)] - f.corners[i]);
      f.edgeStarts[i] = f.corners[i];
   }
   f.planes[0] = float4(gCamDir.xyz, dot(gCamDir.xyz, f.corners[1]));
   f.planes[1] = float4(-gCamDir.xyz, -dot(gCamDir.xyz, f.corners[5]));
   f.numPlanes = 2;
   f.numEdges = 8;
   return f;
}
float Farthest(Frustum f, float3 axis)
{
   float farthest = dot(axis, f.corners[0]);
   for (uint i = 1; i < 8; ++i)
      farthest = max(farthest, dot(axis, f.corners[i]));
   return farthest;
}
// Whether a sphere is outside: beyond a side, or apart from it along the way from an edge to its center.
bool Outside(Frustum f, CSSphere sphere)
{
   uint i;
   for (i = 0; i < f.numPlanes; ++i)
      if (f.planes[i].w - dot(f.planes[i].xyz, sphere.center) >= sphere.radius)
         return true;
   for (i = 0; i < f.numEdges; ++i)
   {
      float along = dot(f.edges[i], sphere.center) - dot(f.edges[i], f.edgeStarts[i]);
      float3 axis = normalize(sphere.center - (f.edgeStarts[i] + max(along, 0.0f) * f.edges[i]));
      if (dot(axis, sphere.center) - Farthest(f, axis) >= sphere.radius)
         return true;
   }
   return false;
}
// Whether a cone is outside: its rims' farthest points lie beyond a side, or apart along an axis square to an edge and
// to the line on the cone's side that faces it.
bool ConeOutside(Frustum f, CSLightSpot l)
{
   float3 axis = l.worldConeAxis;
   uint i;
   for (i = 0; i < f.numPlanes; ++i)
   {
      float3 inwards = -cross(axis, normalize(cross(axis, f.planes[i].xyz)));
      if (max(dot(l.worldConeTopCenter + l.worldConeTopRadius * inwards, f.planes[i].xyz),
              dot(l.worldConeBotCenter + l.worldConeBotRadius * inwards, f.planes[i].xyz)) <= f.planes[i].w)
         return true;
   }
   for (i = 0; i < f.numEdges; ++i)
   {
      float3 square = normalize(cross(axis, f.edges[i]));
      float3 side = float(sign(dot(square, l.worldConeTopCenter - f.edgeStarts[i]))) * square;
      float3 slant = (l.worldConeTopCenter - l.worldConeTopRadius * side) -
                     (l.worldConeBotCenter - l.worldConeBotRadius * side);
      float3 apart = cross(f.edges[i], slant);
      apart *= -float(sign(dot(axis, apart)));
      float3 rim = cross(axis, normalize(cross(apart, axis)));
      if (min(dot(l.worldConeTopCenter - l.worldConeTopRadius * rim, apart),
              dot(l.worldConeBotCenter - l.worldConeBotRadius * rim, apart)) >= Farthest(f, apart))
         return true;
   }
   return false;
}
bool SpotOutside(Frustum f, CSLightSpot l)
{
   return Outside(f, l.worldSphere) || Outside(f, l.worldRoundedConeSphere) || ConeOutside(f, l);
}

void AddToTile(uint tile, uint id)
{
   uint at;
   InterlockedAdd(sCount[tile], 1u, at);
   if (at < kMaxLights)
      sTileLights[tile * kMaxLights + at] = id;
}
// After a kind of light: puts its part of the tile's list, from `first`, in order (the threads race). Returns its end.
uint EndKind(uint tile, uint thread, uint first)
{
   GroupMemoryBarrierWithGroupSync();
   uint end = min(sCount[tile], kMaxLights);
   GroupMemoryBarrierWithGroupSync();
   if (thread == 0)
   {
      uint base = tile * kMaxLights;
      for (uint i = first + 1; i < end; ++i)
      {
         uint id = sTileLights[base + i], k = i;
         for (; k > first && sTileLights[base + k - 1] > id; --k)
            sTileLights[base + k] = sTileLights[base + k - 1];
         sTileLights[base + k] = id;
      }
   }
   GroupMemoryBarrierWithGroupSync();
   return end;
}
// A slice's list, in its own part of gScratchLightIds.
struct List
{
   uint first;
   uint count;
   uint last; // the element in work
};
void Add(inout List list, inout uint count, uint id)
{
   if (list.count >= kMaxLights)
      return;
   list.last = (list.count & 1) != 0 ? list.last | id << 16 : id;
   gScratchLightIds[(list.first + list.count) >> 1] = list.last;
   ++list.count;
   ++count;
}
[numthreads(4, 2, 8)]
void cshader(uint3 group : SV_GroupID, uint3 thread : SV_GroupThreadID)
{
   uint2 tiles = uint2(gTileCounts.xy), tile = group.xy * uint2(4, 2) + thread.xy;
   uint own = thread.y * 4 + thread.x, i;
   if (thread.z == 0)
      sCount[own] = 0;
   GroupMemoryBarrierWithGroupSync();

   bool inside = all(tile < tiles), lit = inside && !(gSceneMask.Load(int3(tile, 0)).x >= 1.0f);
   float tileEnd = gCamDepthRangeParams.x * gTiledDepthRangeBuffer.Load(int3(tile, 0)).y + gCamDepthRangeParams.y;
   TileLines lines = GetTileLines(tile);
   Frustum f = TileFrustum(lines, tileEnd);
   uint numProbes = uint(gNumProbes.x);
   uint2 numAdded = uint2(gNumPosLights.xy), numMultiplied = uint2(gNumNegLights.xy);

   // The tile's lights.
   if (lit)
      for (i = thread.z; i < numProbes; i += 8)
         if (!Outside(f, gLightProbes[i].worldSphere))
            AddToTile(own, i);
   uint probesEnd = EndKind(own, thread.z, 0);
   if (lit)
      for (i = thread.z; i < numAdded.x; i += 8)
         if (!Outside(f, gPointLights[i].worldSphere))
            AddToTile(own, i);
   uint pointsEnd = EndKind(own, thread.z, probesEnd);
   if (lit)
      for (i = thread.z; i < numAdded.y; i += 8)
         if (!SpotOutside(f, gSpotLights[i]))
            AddToTile(own, i);
   uint spotsEnd = EndKind(own, thread.z, pointsEnd);
   if (lit)
      for (i = thread.z; i < numMultiplied.x; i += 8)
         if (!Outside(f, gPointLights[numAdded.x + i].worldSphere))
            AddToTile(own, numAdded.x + i);
   uint multipliedPointsEnd = EndKind(own, thread.z, spotsEnd);
   if (lit)
      for (i = thread.z; i < numMultiplied.y; i += 8)
         if (!SpotOutside(f, gSpotLights[numAdded.y + i]))
            AddToTile(own, numAdded.y + i);
   uint end = EndKind(own, thread.z, multipliedPointsEnd);

   // The slice's.
   if (!inside)
      return;
   uint slice = group.z * kSlices + thread.z, cell = tile.x + tiles.x * (tile.y + tiles.y * slice);
   float sliceStart = 0.125f * float(slice), sliceEnd = min(tileEnd, 0.125f * float(slice + 1));
   CSLightIdRange range = (CSLightIdRange)0;
   if (lit && !(sliceStart >= sliceEnd))
   {
      f = SliceFrustum(lines, sliceStart, sliceEnd);
      List list;
      list.first = cell * kMaxLights;
      list.count = 0;
      list.last = 0;
      for (i = 0; i < end; ++i)
      {
         uint id = sTileLights[own * kMaxLights + i];
         if (i < probesEnd)
         {
            if (!Outside(f, gLightProbes[id].worldSphere))
               Add(list, range.numProbes, id);
         }
         else if (i < pointsEnd || i >= spotsEnd && i < multipliedPointsEnd)
         {
            if (!Outside(f, gPointLights[id].worldSphere))
               Add(list, range.numLights[i < pointsEnd ? 0 : 1], id);
         }
         else if (!SpotOutside(f, gSpotLights[id]))
            Add(list, range.numLights[i < spotsEnd ? 2 : 3], id);
      }
      if (list.count > 0)
      {
         uint elements = (list.count + 1) >> 1, start;
         InterlockedAdd(gLightIdsCount[0], elements, start);
         range.startIndex = start * 2;
         for (i = 0; i < elements; ++i)
            gLightIds[start + i] = gScratchLightIds[(list.first >> 1) + i];
      }
   }
   gLightIdRanges[cell] = range;
}
