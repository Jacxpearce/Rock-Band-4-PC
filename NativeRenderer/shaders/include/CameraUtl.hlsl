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

// The camera-space position at a screen position, from its depth as a fraction of the far plane. The camera
// looks down +y. The extents are the view's corners (0, 0), (1, 0), (0, 1) and (1, 1) in screen UV, each x and z
// at depth 0 (xy) and at the far plane (zw), as the PS4's decal programs read them (default_decal_unlit).
float3 CalcCamspacePosAtScreenUV(float2 screenUV, float depthFrac, float4 nearFar, float4 viewExtents[4])
{
   float4 corner = lerp(lerp(viewExtents[0], viewExtents[1], screenUV.x),
                        lerp(viewExtents[2], viewExtents[3], screenUV.x), screenUV.y);
   float2 xz = lerp(corner.xy, corner.zw, depthFrac);
   return float3(xz.x, UnpackCameraNearFarParams(nearFar).far * depthFrac, xz.y);
}
#endif
