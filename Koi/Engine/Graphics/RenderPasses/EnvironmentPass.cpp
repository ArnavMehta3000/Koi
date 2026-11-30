#include "Koi/Engine/Graphics/RenderPasses/EnvironmentPass.h"
#include "Koi/Engine/Content/Shaders/Interop/Environment.hlsli"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/Graphics/GPUTexture.h"
#include "Koi/Engine/Graphics/RendererResources.h"
#include "Koi/Engine/Graphics/RenderScene.h"
#include "Koi/Engine/Resources/AssetRegistry.h"
#include "Koi/Engine/RHI/Device.h"
#include "Koi/Engine/Runtime/Engine.h"
#include <algorithm>
#include <bit>

namespace koi
{
	namespace
	{
		constexpr ComputePipeline kEquirectToCube{ .ComputeShader = "engine://Content/Shaders/EquirectToCubeCS" };

		constexpr u32 kMinFaceSize = 32;
		constexpr u32 kMaxFaceSize = 1024;  // 48 MB at RGBA16F
	}

	EnvironmentPass::~EnvironmentPass()
	{
		if (m_config.Device && m_cube)
		{
			m_config.Device->Destroy(m_cube);
		}
	}

	void EnvironmentPass::Record(RenderGraph& graph, const RenderView&, const RenderScene& scene)
	{
		ZoneScoped;
		if (!scene.GetSky() || !m_config.Device || !m_config.Resources) return;

		const RenderSky&  sky   = *scene.GetSky();
		const GPUTexture* image = Engine::Get().GetSubsystem<AssetRegistry>().Cache<GPUTexture>().Get(sky.Image);

		// A face spans a quarter of the equirect's width, so this keeps its texel density
		const u32 faceSize = image ? std::clamp(std::bit_ceil(image->Width / 4), kMinFaceSize, kMaxFaceSize) : kMinFaceSize;

		const Texture* existing = m_config.Device->Get(m_cube);
		if (!existing || existing->Desc.Width != faceSize)
		{
			if (m_cube)
			{
				m_config.Device->Destroy(m_cube);
			}
			m_cube = m_config.Device->CreateTexture(TextureDesc
			{
				.Width        = faceSize,
				.Height       = faceSize,
				.DepthOrArray = 6,
				.Format       = Format::R16G16B16A16_FLOAT,
				.Usage        = TextureUsage::ShaderRead | TextureUsage::ShaderWrite,
				.Cube         = true,
				.DebugName    = "Environment Cube",
			});
			m_baked.reset();
		}

		RGTexture cube = graph.ImportTexture(m_cube, "EnvironmentCube");

		const BakeKey key{ .Image = sky.Image, .Loaded = image != nullptr, .Rotation = sky.Data.Rotation };
		if (m_baked != key)
		{
			const DescriptorIndex imageIndex = image ? image->SRVIndex : m_config.Resources->WhiteTextureSRV;

			graph.AddPass<ComputePass>("Equirect To Cube",
				[&](RGBuilder& b) { cube = b.Write(cube); },
				[this, key, cube, faceSize, imageIndex](ComputeContext& ctx)
				{
					if (!ctx.SetPipeline(kEquirectToCube)) return;
					ctx.SetRootConstants(EquirectToCubeRootConstants
					{
						.ImageIndex   = imageIndex,
						.SamplerIndex = m_config.Resources->LatLongSampler,
						.CubeIndex    = ctx.UAV(cube),
						.FaceSize     = faceSize,
						.Rotation     = key.Rotation,
					});

					const auto& group = ctx.GetThreadGroup();
					ctx.Dispatch((faceSize + group[0] - 1) / group[0], (faceSize + group[1] - 1) / group[1], 6);
					m_baked = key;
				});
		}

		graph.GetBlackboard().Add(EnvironmentMap{ .Cube = cube });
	}
}
