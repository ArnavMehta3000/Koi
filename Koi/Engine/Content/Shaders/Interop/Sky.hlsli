#ifndef _KOI_INTEROP_SKY_HLSLI_
#define _KOI_INTEROP_SKY_HLSLI_
#include "Interop.hlsli"

KOI_INTEROP_BEGIN

struct SkyRootConstants
{
	Matrix          InvViewProjection;  // clip -> world, to rebuild the view ray
	Vector3         CameraPosition;
	DescriptorIndex CubeIndex;          // the environment TextureCube, rotation baked in
	Vector3         Radiance;           // color * intensity, multiplies the cube
	DescriptorIndex SamplerIndex;
};
KOI_CHECK_SIZE(SkyRootConstants, 96);

KOI_INTEROP_END

#endif
