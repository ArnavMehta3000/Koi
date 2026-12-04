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
		constexpr ComputePipeline kSHProject     { .ComputeShader = "engine://Content/Shaders/SHProjectCS" };

		constexpr u32 kMinFaceSize      = 32;
		constexpr u32 kMaxFaceSize      = 1024;  // 48 MB at RGBA16F
		constexpr u32 kSHSamplesPerEdge = 256;   // dense enough not to skip a small HDR sun
	}

	EnvironmentPass::~EnvironmentPass()
	{
		if (!m_config.Device) return;

		if (m_cube)
		{
			m_config.Device->Destroy(m_cube);
		}
		if (m_irradianceSH)
		{
			m_config.Device->Destroy(m_irradianceSH);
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
			m_projected.reset();
		}

		if (!m_irradianceSH)
		{
			m_irradianceSH = m_config.Device->CreateBuffer(BufferDesc
			{
				.Size      = SH9_COEFFICIENT_COUNT * sizeof(Vector4),
				.Stride    = sizeof(Vector4),
				.Usage     = BufferUsage::Storage,
				.DebugName = "Irradiance SH",
			});
		}

		RGTexture cube = graph.ImportTexture(m_cube, "EnvironmentCube");
		RGBuffer  sh   = graph.ImportBuffer(m_irradianceSH, "IrradianceSH");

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

		if (m_projected != key)
		{
			graph.AddPass<ComputePass>("Project Irradiance SH",
				[&](RGBuilder& b)
				{
					b.Read(cube);
					sh = b.Write(sh);
				},
				[this, key, cube, sh, samples = std::min(faceSize, kSHSamplesPerEdge)](ComputeContext& ctx)
				{
					if (m_baked != key || !ctx.SetPipeline(kSHProject)) return;
					ctx.SetRootConstants(SHProjectRootConstants
					{
						.CubeIndex    = ctx.SRV(cube),
						.SamplerIndex = m_config.Resources->LinearClampSampler,
						.OutputIndex  = ctx.UAV(sh),
						.SampleSize   = samples,
					});
					ctx.Dispatch(1);
					m_projected = key;
				});
		}

		graph.GetBlackboard().Add(EnvironmentMap
		{
			.Cube         = cube,
			.IrradianceSH = sh,
			.Radiance     = sky.Data.Color * sky.Data.Intensity,
		});
	}
}
