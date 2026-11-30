#ifndef _KOI_INTEROP_SKY_HLSLI_
#define _KOI_INTEROP_SKY_HLSLI_
#include "Interop.hlsli"

KOI_INTEROP_BEGIN

struct SkyRootConstants
{
	Matrix          InvViewProjection;  // clip -> world, to rebuild the view ray
	Vector3         CameraPosition;
	f32             Rotation;           // around world up, radians
	Vector3         Radiance;           // color * intensity, multiplies the image
	DescriptorIndex ImageIndex;         // equirectangular Texture2D, white without an image
	DescriptorIndex SamplerIndex;       // wraps U, clamps V
};
KOI_CHECK_SIZE(SkyRootConstants, 100);

KOI_INTEROP_END

#endif
