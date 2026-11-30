#ifndef _KOI_INTEROP_ENVIRONMENT_HLSLI_
#define _KOI_INTEROP_ENVIRONMENT_HLSLI_
#include "Interop.hlsli"

KOI_INTEROP_BEGIN

struct EquirectToCubeRootConstants
{
	DescriptorIndex ImageIndex;    // equirectangular Texture2D
	DescriptorIndex SamplerIndex;  // wraps U, clamps V
	DescriptorIndex CubeIndex;     // RWTexture2DArray, one slice per face
	u32             FaceSize;
	f32             Rotation;      // around world up, radians
};
KOI_CHECK_SIZE(EquirectToCubeRootConstants, 20);

KOI_INTEROP_END

#endif
