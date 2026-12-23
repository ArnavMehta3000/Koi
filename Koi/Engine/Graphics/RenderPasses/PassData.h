#pragma once
#include "Koi/Engine/Content/Shaders/Interop/View.hlsli"
#include "Koi/Engine/RHI/RenderGraph/RGHandles.h"
#include "Koi/Engine/Math/MathTypes.h"
#include <vector>

namespace koi
{
	// Blackboard entries passes publish for each other

	// set by ViewRenderer
	struct ViewData
	{
		ViewConstants Constants;      // the camera's b1
		u64           Materials = 0;  // GPU address of this frame's material table

		// Points c at another view, keeping its per-frame values
		static void Aim(ViewConstants& c, const Matrix& view, const Matrix& proj, Vector2 targetSize, f32 nearZ, f32 farZ)
		{
			c.View              = view;
			c.Projection        = proj;
			c.ViewProjection    = view * proj;
			c.InvView           = view.Invert();
			c.InvProjection     = proj.Invert();
			c.InvViewProjection = c.ViewProjection.Invert();
			c.CameraPosition    = c.InvView.Translation();
			c.CameraForward     = c.InvView.Forward();
			c.TargetSize        = targetSize;
			c.InvTargetSize     = Vector2(1.0f / targetSize.x, 1.0f / targetSize.y);
			c.NearZ             = nearZ;
			c.FarZ              = farZ;
		}
	};

	struct SkinnedVertices  // absent when nothing is skinned this frame
	{
		std::vector<u32>      SlotOfObject;  // RenderScene object index -> Buffers, ~0u for one drawn in its bind pose
		std::vector<RGBuffer> Buffers;       // posed copy of each skinned object's vertex buffer

		[[nodiscard]] RGBuffer For(u32 sceneObject) const
		{
			return sceneObject < SlotOfObject.size() && SlotOfObject[sceneObject] != ~0u ? Buffers[SlotOfObject[sceneObject]] : RGBuffer{};
		}
	};

	struct ShadowData  // absent when nothing casts a shadow this frame
	{
		RGTexture ShadowMap;
		Matrix    LightViewProjection = Matrix::Identity;
	};

	struct GBufferData
	{
		RGTexture Albedo;    // RGB + AO (RGBA8_UNORM_SRGB: encoded on write, decoded on read)
		RGTexture Normals;   // Octahedral world normal (RG16_UNORM)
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
		RGTexture Specular;      // Cube prefiltered by GGX, roughness = mip / (mips - 1)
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
