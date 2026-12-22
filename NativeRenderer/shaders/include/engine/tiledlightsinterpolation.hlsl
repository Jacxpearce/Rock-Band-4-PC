// The light of a pixel in four, spread to its 2x2 pixels (each with its own material) between the ones around it.
#include "Engine.hlsl"
Texture2D gSrcLightAccumBuffer : register(t0);
Texture2D gGBuffer0 : register(t1);          // color, metallicity
Texture2D gLightInterpBuffer : register(t2); // for each: diffuse (w: is to be spread), then specular beside it
RWTexture2D<float4> gDstLightAccumBuffer : register(u100);
cbuffer RndCShaderTiledLightsInterpolation : register(b8)
{
   float4 gDimensions;
};
struct Light
{
   float3 diffuse;
   float3 specular;
};
Light LoadLight(uint2 p)
{
   Light l;
   l.diffuse = gLightInterpBuffer.Load(int3(p.x * 2, p.y, 0)).rgb;
   l.specular = gLightInterpBuffer.Load(int3(p.x * 2 + 1, p.y, 0)).rgb;
   return l;
}
Light Add(Light a, Light b)
{
   a.diffuse += b.diffuse;
   a.specular += b.specular;
   return a;
}
void Shade(uint2 p, Light l, float share)
{
   float4 g = gGBuffer0.Load(int3(p, 0));
   float3 c = gSrcLightAccumBuffer.Load(int3(p, 0)).rgb +
              share * (g.rgb * (1.0f - g.a) * l.diffuse + ((g.rgb - 0.04f) * g.a + 0.04f) * l.specular);
   gDstLightAccumBuffer[p] = float4(max(c, 0.0f), 1.0f);
}
[numthreads(8, 8, 1)]
void cshader(uint3 id : SV_DispatchThreadID)
{
   uint2 p = id.xy * 2;
   if (any(p + 2 >= uint2(gDimensions.xy)) || gLightInterpBuffer.Load(int3(p.x, id.y, 0)).w == 0.0f)
      return;
   Light a = LoadLight(id.xy), b = LoadLight(id.xy + uint2(1, 0));
   Light c = LoadLight(id.xy + uint2(0, 1)), d = LoadLight(id.xy + uint2(1, 1));
   Shade(p, a, 1.0f);
   Shade(p + uint2(1, 0), Add(a, b), 0.5f);
   Shade(p + uint2(0, 1), Add(a, c), 0.5f);
   Shade(p + uint2(1, 1), Add(Add(a, b), Add(c, d)), 0.25f);
}
