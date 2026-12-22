// A buffer or texture filled with one value.
#include "Engine.hlsl"
cbuffer RndCShaderClearBuffer : register(b8)
{
   float4 gClearColor;
};
#if CLEAR_UINT
RWStructuredBuffer<uint> gUintBuffer : register(u100);
[numthreads(64, 1, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   uint count, stride;
   gUintBuffer.GetDimensions(count, stride);
   if (id.x < count)
      gUintBuffer[id.x] = uint(gClearColor.x);
}
#elif CLEAR_FLOAT4
RWStructuredBuffer<float4> gFloat4Buffer : register(u103);
[numthreads(64, 1, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   gFloat4Buffer[id.x] = gClearColor;
}
#elif CLEAR_UINT_2D
RWTexture2D<uint> gUintTex2D : register(u102);
[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   gUintTex2D[id.xy] = uint(gClearColor.x);
}
#else
RWTexture2D<float4> gFloat4Tex2D : register(u105);
[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   gFloat4Tex2D[id.xy] = gClearColor;
}
#endif
