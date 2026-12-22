// The vertex program of every full-screen pass: a mesh in clip space, once its instance's transform is applied.
#include "Engine.hlsl"
struct Input
{
   [[vk::location(0)]] float3 position : POSITION;
   [[vk::location(5)]] float2 uv : TEXCOORD0;
   [[vk::location(8)]] float4 row0 : TEXCOORD8;
   [[vk::location(9)]] float4 row1 : TEXCOORD9;
   [[vk::location(10)]] float4 row2 : TEXCOORD10;
};
struct Output
{
   PARAM(0) float2 uv : TEXCOORD0;
   float4 position : SV_Position;
};
Output vshader(Input i)
{
   Output o;
   float4 p = float4(i.position, 1.0f);
   o.uv = i.uv;
   o.position = float4(dot(i.row0, p), dot(i.row1, p), dot(i.row2, p), 1.0f);
   return o;
}
