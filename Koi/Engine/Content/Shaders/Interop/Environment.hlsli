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

// L2 spherical harmonics: StructuredBuffer<float4> of this many RGB coefficients, w unused
static const u32 SH9_COEFFICIENT_COUNT = 9;
static const u32 SH_PROJECT_GROUP_SIZE = 16;  // one 16x16 group projects the whole cube

struct SHProjectRootConstants
{
	DescriptorIndex CubeIndex;     // TextureCube, the baked environment
	DescriptorIndex SamplerIndex;
	DescriptorIndex OutputIndex;   // RWStructuredBuffer<float4>
	u32             SampleSize;    // samples per face edge
};
KOI_CHECK_SIZE(SHProjectRootConstants, 16);

KOI_INTEROP_END

#endif
