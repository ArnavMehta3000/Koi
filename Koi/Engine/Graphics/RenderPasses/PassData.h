#pragma once
#include "Koi/Engine/RHI/RenderGraph/RGHandles.h"
#include "Koi/Engine/Math/MathTypes.h"

namespace koi
{
	// Blackboard entries passes publish for each other

	struct ShadowData  // absent when nothing casts a shadow this frame
	{
		RGTexture ShadowMap;
		Matrix    LightViewProjection = Matrix::Identity;
	};

	struct GBufferData
	{
		RGTexture Albedo;    // RGB + AO (RGBA8_UNORM_SRGB: encoded on write, decoded on read)
		RGTexture Normals;   // XYZ + MatID (RGBA16_UNORM)
		RGTexture Material;  // Roughness/Metallic/Specular + unused A (RGBA8_UNORM)
	};

	struct SceneDepth
	{
		RGTexture Depth;  // D32
	};

	struct SceneColor  // HDR: the G-buffer pass starts it with emissive, lighting adds to it
	{
		RGTexture Color;
	};

	struct EnvironmentMap  // absent without a Sky
	{
		RGTexture Cube;          // radiance, sky rotation baked in, color and intensity not
		RGBuffer  IrradianceSH;  // SH9_COEFFICIENT_COUNT float4s projected from Cube
		Vector3   Radiance;      // sky color * intensity, multiplies both
	};

	struct ExposureData
	{
		RGBuffer Exposure;  // one float the tonemapper scales SceneColor by
	};

	struct DisplayColor  // tonemapped LDR; overlays draw on it
	{
		RGTexture Color;
	};
}
