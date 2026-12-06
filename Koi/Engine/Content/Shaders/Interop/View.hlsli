#ifndef _KOI_INTEROP_VIEW_HLSLI_
#define _KOI_INTEROP_VIEW_HLSLI_
#include "Interop.hlsli"

KOI_INTEROP_BEGIN

// Root CBV at b1: the view being rendered, a camera or a shadow-casting light
struct ViewConstants
{
	Matrix View;
	Matrix Projection;
	Matrix ViewProjection;
	Matrix InvView;
	Matrix InvProjection;
	Matrix InvViewProjection;

	Vector3 CameraPosition;
	f32     Time;
	Vector3 CameraForward;
	f32     DeltaTime;
	Vector2 TargetSize;
	Vector2 InvTargetSize;

	f32             NearZ;
	f32             FarZ;
	u32             FrameIndex;
	DescriptorIndex MaterialBufferIndex;
};
KOI_CHECK_SIZE(ViewConstants, 448);

KOI_INTEROP_END

#endif
