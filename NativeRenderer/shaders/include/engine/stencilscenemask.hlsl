// A grid of quads, one for each tile: a tile wholly in the scene mask at depth 0, any other out of view.
#include "Engine.hlsl"
Texture2D gUnrefinedMask : register(t0);
cbuffer RndShaderStencilSceneMask : register(b8)
{
   float2 gTileCounts;
};
struct Input
{
   [[vk::location(0)]] float3 position : POSITION;
   [[vk::location(8)]] float4 row0 : TEXCOORD8;
   [[vk::location(9)]] float4 row1 : TEXCOORD9;
   uint vertexId : SV_VertexID;
};
float4 vshader(Input i) : SV_Position
{
   uint tile = i.vertexId >> 2, across = uint(gTileCounts.x);
   float mask = gUnrefinedMask.Load(int3(tile % across, tile / across, 0)).x;
   float4 p = float4(i.position, 1.0f);
   return float4(dot(i.row0, p), dot(i.row1, p), mask >= 1.0f ? 0.0f : 2.0f, 1.0f);
}
