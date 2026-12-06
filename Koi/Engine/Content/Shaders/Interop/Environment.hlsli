#ifndef _KOI_INTEROP_ENVIRONMENT_HLSLI_
#define _KOI_INTEROP_ENVIRONMENT_HLSLI_
#include "Interop.hlsli"

KOI_INTEROP_BEGIN

struct EquirectToCubeRootConstants
{
	DescriptorIndex ImageIndex;  // equirectangular Texture2D
	DescriptorIndex CubeIndex;   // RWTexture2DArray, one slice per face
	u32             FaceSize;
	f32             Rotation;    // around world up, radians
};
KOI_CHECK_SIZE(EquirectToCubeRootConstants, 16);

struct DownsampleCubeRootConstants
{
	DescriptorIndex SourceIndex;  // RWTexture2DArray, mip N-1
	DescriptorIndex DestIndex;    // RWTexture2DArray, mip N
	u32             DestSize;
};
KOI_CHECK_SIZE(DownsampleCubeRootConstants, 12);

struct PrefilterCubeRootConstants
{
	DescriptorIndex EnvironmentIndex;  // TextureCube, full mip chain
	DescriptorIndex OutputIndex;       // RWTexture2DArray, one mip of the specular cube
	u32             OutputSize;        // that mip's face size
	u32             SourceSize;        // environment mip 0 face size
	u32             SourceMips;
	f32             Roughness;         // as stored in the G-buffer
};
KOI_CHECK_SIZE(PrefilterCubeRootConstants, 24);

// L2 spherical harmonics: StructuredBuffer<float4> of this many RGB coefficients, w unused
static const u32 SH9_COEFFICIENT_COUNT = 9;
static const u32 SH_PROJECT_GROUP_SIZE = 16;  // one 16x16 group projects the whole cube

struct SHProjectRootConstants
{
	DescriptorIndex CubeIndex;    // TextureCube, the baked environment
	DescriptorIndex OutputIndex;  // RWStructuredBuffer<float4>
	u32             SampleSize;   // samples per face edge
	u32             SampleMip;    // the mip whose face is SampleSize wide, one texel per sample
};
KOI_CHECK_SIZE(SHProjectRootConstants, 16);

KOI_INTEROP_END

#endif
