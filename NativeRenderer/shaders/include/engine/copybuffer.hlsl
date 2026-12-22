// A buffer or texture copied to one of its size.
#include "Engine.hlsl"
#if COPY_UINT
StructuredBuffer<uint> gSrcUintBuffer : register(t4);
RWStructuredBuffer<uint> gDestUintBuffer : register(u100);
[numthreads(64, 1, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   uint count, stride;
   gDestUintBuffer.GetDimensions(count, stride);
   if (id.x < count)
      gDestUintBuffer[id.x] = gSrcUintBuffer[id.x];
}
#elif COPY_FLOAT4
StructuredBuffer<float4> gSrcFloat4Buffer : register(t5);
RWStructuredBuffer<float4> gDestFloat4Buffer : register(u103);
[numthreads(64, 1, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   gDestFloat4Buffer[id.x] = gSrcFloat4Buffer[id.x];
}
#elif COPY_UINT_2D
Texture2D<uint> gSrcUintTex2D : register(t1);
RWTexture2D<uint> gDestUintTex2D : register(u102);
[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   gDestUintTex2D[id.xy] = gSrcUintTex2D.Load(int3(id.xy, 0));
}
#else
Texture2D gSrcFloat4Tex2D : register(t3);
RWTexture2D<float4> gDestFloat4Tex2D : register(u105);
[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   gDestFloat4Tex2D[id.xy] = gSrcFloat4Tex2D.Load(int3(id.xy, 0));
}
#endif
