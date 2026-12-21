// RB4Recomp's own CameraUtl.hlsl (see Common.hlsl).
#ifndef RB4_CAMERA_UTL_HLSL
#define RB4_CAMERA_UTL_HLSL
#include "Common.hlsl"

struct CameraNearFarParams
{
   float near;
   float far;
};

// Per render target slice (one, outside VR and cube maps; up to 6), 10 float4 rows: the view-projection (4), the
// camera's transform (3) and its inverse (3), in the order the game's compiled vertex programs read them.
cbuffer Camera : register(b2)
{
   float4 gCameraNearFarParams : packoffset(c0);
   float4 gCameraMiscParams : packoffset(c1);
   float4 gCameraViewExtents[4] : packoffset(c2);
   float4 gCameraRTSlicedData[60] : packoffset(c6);
};

#define RB4_CAMERA_ROW(data, slice, row) ((data)[(slice) * 10 + (row)])
#define GetViewProjection(data, slice) \
   float4x4(RB4_CAMERA_ROW(data, slice, 0), RB4_CAMERA_ROW(data, slice, 1), RB4_CAMERA_ROW(data, slice, 2), RB4_CAMERA_ROW(data, slice, 3))
#define GetCameraXfm(data, slice) \
   float3x4(RB4_CAMERA_ROW(data, slice, 4), RB4_CAMERA_ROW(data, slice, 5), RB4_CAMERA_ROW(data, slice, 6))
#define GetCameraXfmInverse(data, slice) \
   float3x4(RB4_CAMERA_ROW(data, slice, 7), RB4_CAMERA_ROW(data, slice, 8), RB4_CAMERA_ROW(data, slice, 9))
#define GetCameraPos(data, slice) GetTransformPos(GetCameraXfm(data, slice))

CameraNearFarParams UnpackCameraNearFarParams(float4 packed)
{
   CameraNearFarParams p;
   p.near = packed.x;
   p.far = packed.y;
   return p;
}

// The camera-space position at a screen position, from its depth as a fraction of the far plane. The
// camera looks down +y (the sources divide camspacePos.y by the far plane).
float3 CalcCamspacePosAtScreenUV(float2 screenUV, float depthFrac, float4 nearFar, float4 viewExtents[4])
{
   float y = depthFrac * UnpackCameraNearFarParams(nearFar).far;
   float2 ndc = float2(screenUV.x * 2.0f - 1.0f, 1.0f - screenUV.y * 2.0f);
   return float3(ndc.x * viewExtents[0].x * y, y, ndc.y * viewExtents[0].y * y);  // shortcut: which of the 4 holds the extents is unchecked (M3)
}
#endif
