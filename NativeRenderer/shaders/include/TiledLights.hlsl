// RB4Recomp's own: the engine's light buffers, as its CPU side writes them (the members and offsets of the compiled
// programs' reflection), for the forward lit materials (TiledFwdLightingUtl.hlsl) and the engine's own tiled lighting
// (engine/tiledlights*.hlsl).
#ifndef RB4_TILED_LIGHTS_HLSL
#define RB4_TILED_LIGHTS_HLSL
struct CSLightIdRange
{
   uint numLights[4];
   uint numProbes;
   uint startIndex;
   float2 _pad1;
};

struct CSPlane
{
   float a;
   float b;
   float c;
   float d;
};

struct CSSphere
{
   float3 center;
   float radius;
};

struct CSLightPoint
{
   float3 color;
   int isVolumetric;
   float3 falloffParams;
   int illumType;
   float2 lightWrapParams;
   int cookieIndex;
   int shadowMapIndex;
   float3 posCamSpace;
   uint environBits;
   row_major float3x4 camToLightXfm;
   row_major float3x4 worldToLightXfm;
   CSPlane clipPlaneCamSpace;
   float bulbRadius;
   float _pad1;
   float _pad2;
   float _pad3;
   CSSphere worldSphere;
};

struct CSLightSpot
{
   float3 color;
   int isVolumetric;
   float3 angleFalloffParams;
   int illumType;
   float3 posCamSpace;
   uint environBits;
   float2 lightWrapParams;
   float2 sphereDepthRange;
   float4 distanceFalloffParams;
   row_major float3x4 camToLightXfm;
   row_major float3x4 worldToLightXfm;
   CSPlane clipPlaneCamSpace;
   float4 cookieParams;
   int cookieIndex;
   int shadowDepthMapIndex;
   int shadowMapIndex;
   int shadowCastContext;
   float4 shadowParams;
   float4 shadowNearFarParams;
   float bulbRadius;
   float _pad1;
   float _pad2;
   float _pad3;
   CSSphere worldSphere;
   float3 worldConeAxis;
   float _pad4;
   float3 worldConeTopCenter;
   float worldConeTopRadius;
   float3 worldConeBotCenter;
   float worldConeBotRadius;
   CSSphere worldRoundedConeSphere;
};

struct CSLightDirectional
{
   float3 color;
   int isVolumetric;
   float3 directionCamSpace;
   int illumType;
   float2 lightWrapParams;
   uint environBits;
   float _pad1;
   float2 cookieScale;
   int cookieIndex;
   float _pad2;
   row_major float3x4 camToLightXfm;
};

struct CSLightProbe
{
   uint indexA;
   uint indexB;
   float blendAmount;
   float _pad1;
   float3 falloffParams;
   float _pad2;
   row_major float3x4 camToLightXfm;
   CSSphere worldSphere;
};

// A cube map array's texel position as the PS4 program computes it (v_cubeid, v_cubesc, v_cubetc, v_cubema), in the
// 2D array the cube faces are drawn as (6 a cube: shadPS4's layout).
float3 Rb4CubeArrayCoord(float3 d, float index)
{
   float3 a = abs(d);
   float face, sc, tc, ma;
   if (a.z >= a.x && a.z >= a.y)
   {
      face = d.z < 0.0f ? 5.0f : 4.0f;
      sc = d.z < 0.0f ? -d.x : d.x;
      tc = -d.y;
      ma = d.z;
   }
   else if (a.y >= a.x)
   {
      face = d.y < 0.0f ? 3.0f : 2.0f;
      sc = d.x;
      tc = d.y < 0.0f ? -d.z : d.z;
      ma = d.y;
   }
   else
   {
      face = d.x < 0.0f ? 1.0f : 0.0f;
      sc = d.x < 0.0f ? d.z : -d.z;
      tc = -d.y;
      ma = d.x;
   }
   float r = 1.0f / abs(2.0f * ma);
   return float3(sc * r + 0.5f, tc * r + 0.5f, round(index) * 6.0f + face);
}
#endif
