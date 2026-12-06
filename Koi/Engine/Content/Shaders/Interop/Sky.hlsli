#ifndef _KOI_INTEROP_SKY_HLSLI_
#define _KOI_INTEROP_SKY_HLSLI_
#include "Interop.hlsli"

KOI_INTEROP_BEGIN

struct SkyRootConstants
{
	Vector3         Radiance;   // color * intensity, multiplies the cube
	DescriptorIndex CubeIndex;  // the environment TextureCube, rotation baked in
};
KOI_CHECK_SIZE(SkyRootConstants, 16);

KOI_INTEROP_END

#endif
