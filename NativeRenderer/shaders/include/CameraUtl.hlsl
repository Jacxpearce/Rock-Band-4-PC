// RB4Recomp's own CameraUtl.hlsl (see Common.hlsl).
#ifndef RB4_CAMERA_UTL_HLSL
#define RB4_CAMERA_UTL_HLSL
#include "Common.hlsl"

// One per render target slice (one outside VR and cube maps).
struct CameraRTSlicedData
{
   float4x4 viewProjection;
   float3x4 camXfm;
   float3x4 camXfmInverse;
};

struct CameraNearFarParams
{
   float near;
   float far;
};

// shortcut: layout provisional until M2 (see Common.hlsl's Scene).
cbuffer Camera : register(b1)
{
   CameraRTSlicedData gCameraRTSlicedData[HX_NUM_RT_SLICES];
   float4 gCameraNearFarParams;
   float4 gCameraViewExtents;
};

#define GetViewProjection(data, slice) ((data)[(slice)].viewProjection)
#define GetCameraXfm(data, slice) ((data)[(slice)].camXfm)
#define GetCameraXfmInverse(data, slice) ((data)[(slice)].camXfmInverse)
#define GetCameraPos(data, slice) GetTransformPos((data)[(slice)].camXfm)

CameraNearFarParams UnpackCameraNearFarParams(float4 packed)
{
   CameraNearFarParams p;
   p.near = packed.x;
   p.far = packed.y;
   return p;
}

// The camera-space position at a screen position, from its depth as a fraction of the far plane. The
// camera looks down +y (the sources divide camspacePos.y by the far plane).
float3 CalcCamspacePosAtScreenUV(float2 screenUV, float depthFrac, float4 nearFar, float4 viewExtents)
{
   float y = depthFrac * UnpackCameraNearFarParams(nearFar).far;
   float2 ndc = float2(screenUV.x * 2.0f - 1.0f, 1.0f - screenUV.y * 2.0f);
   return float3(ndc.x * viewExtents.x * y, y, ndc.y * viewExtents.y * y);
}
#endif
