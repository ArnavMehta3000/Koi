#ifndef _KOI_INTEROP_LIGHTING_HLSLI_
#define _KOI_INTEROP_LIGHTING_HLSLI_
#include "Interop.hlsli"

KOI_INTEROP_BEGIN

enum class LightType : u32
{
	Directional,
	Point,
};

// StructuredBuffer element, one per light. Rebuilt every frame
struct GPULight
{
	Vector3   Position;   // world position (point lights)
	LightType Type;
	Vector3   Direction;  // world forward (directional lights)
	f32       Range;      // point-light attenuation cutoff
	Vector3   Color;      // linear RGB
	f32       Intensity;

	Matrix          ShadowMatrix;    // world -> shadow clip
	DescriptorIndex ShadowMapIndex;  // INVALID_DESCRIPTOR when this light casts no shadow
	f32             ShadowBias;
};
KOI_CHECK_SIZE(GPULight, 120);

// Root constants for the full-screen deferred lighting pass
struct LightingRootConstants
{
	Vector3         SkyRadiance;        // sky color * intensity, scales the SH
	DescriptorIndex IrradianceSHIndex;  // StructuredBuffer<float4>, INVALID_DESCRIPTOR without a sky
	DescriptorIndex SpecularCubeIndex;  // TextureCube, roughness = mip / (SpecularMips - 1)
	u32             SpecularMips;
	DescriptorIndex AlbedoIndex;        // G-buffer SRVs, in the global heap
	DescriptorIndex NormalIndex;
	DescriptorIndex MaterialIndex;
	DescriptorIndex DepthIndex;
	DescriptorIndex LightBufferIndex;   // StructuredBuffer<GPULight>
	u32             LightCount;
};
KOI_CHECK_SIZE(LightingRootConstants, 48);

KOI_INTEROP_END

#endif
