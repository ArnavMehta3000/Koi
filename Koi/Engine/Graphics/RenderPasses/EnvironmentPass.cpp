#include "Koi/Engine/Graphics/RenderPasses/EnvironmentPass.h"
#include "Koi/Engine/Content/Shaders/Interop/Environment.hlsli"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/Graphics/GPUTexture.h"
#include "Koi/Engine/Graphics/Renderer.h"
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
		constexpr ComputePipeline kDownsample    { .ComputeShader = "engine://Content/Shaders/DownsampleCubeCS" };
		constexpr ComputePipeline kSHProject     { .ComputeShader = "engine://Content/Shaders/SHProjectCS" };
		constexpr ComputePipeline kPrefilter     { .ComputeShader = "engine://Content/Shaders/PrefilterCubeCS" };

		constexpr u32 kMinFaceSize      = 32;
		constexpr u32 kMaxFaceSize      = 1024;  // 48 MB at RGBA16F
		constexpr u32 kSHSamplesPerEdge = 256;   // dense enough not to skip a small HDR sun
		constexpr u32 kMaxSpecularSize  = 256;
		constexpr u32 kSpecularMips     = 6;     // roughness 0, 0.2, ... 1

		u32 GroupCount(const ComputeContext& ctx, u32 size, u32 axis)
		{
			const u32 group = ctx.GetThreadGroup()[axis];
			return (size + group - 1) / group;
		}
	}

	EnvironmentPass::~EnvironmentPass()
	{
		if (!m_config.Device) return;

		if (m_cube)
		{
			m_config.Device->Destroy(m_cube);
		}
		if (m_specularCube)
		{
			m_config.Device->Destroy(m_specularCube);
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
		const u32 mipCount = std::bit_width(faceSize);  // down to 1x1

		const u32 specularSize = std::min(faceSize, kMaxSpecularSize);
		const u32 specularMips = std::min(kSpecularMips, u32(std::bit_width(specularSize)));

		const Texture* existing = m_config.Device->Get(m_cube);
		if (!existing || existing->Desc.Width != faceSize)
		{
			const auto recreate = [&](TextureHandle& cube, u32 size, u32 mips, std::string_view name)
			{
				if (cube)
				{
					m_config.Device->Destroy(cube);
				}
				cube = m_config.Device->CreateTexture(TextureDesc
				{
					.Width        = size,
					.Height       = size,
					.DepthOrArray = 6,
					.MipLevels    = mips,
					.Format       = Format::R16G16B16A16_FLOAT,
					.Usage        = TextureUsage::ShaderRead | TextureUsage::ShaderWrite,
					.Cube         = true,
					.DebugName    = name,
				});
			};
			recreate(m_cube, faceSize, mipCount, "Environment Cube");
			recreate(m_specularCube, specularSize, specularMips, "Specular Cube");
			m_baked.reset();
			m_projected.reset();
			m_prefiltered.reset();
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

		RGTexture cube     = graph.ImportTexture(m_cube, "EnvironmentCube");
		RGTexture specular = graph.ImportTexture(m_specularCube, "SpecularCube");
		RGBuffer  sh   = graph.ImportBuffer(m_irradianceSH, "IrradianceSH");

		const BakeKey key
		{
			.Image    = sky.Image,
			.Loaded   = image != nullptr,
			.Rotation = sky.Data.Rotation,
			.Shaders  = Engine::Get().GetSubsystem<Renderer>().GetShaderGeneration(),
		};
		if (m_baked != key)
		{
			const DescriptorIndex imageIndex = image ? image->SRVIndex : m_config.Resources->WhiteTextureSRV;

			graph.AddPass<ComputePass>("Bake Environment Cube",
				[&](RGBuilder& b) { cube = b.Write(cube); },
				[this, key, cube, faceSize, mipCount, imageIndex](ComputeContext& ctx)
				{
					if (!ctx.SetPipeline(kEquirectToCube)) return;
					ctx.SetRootConstants(EquirectToCubeRootConstants
					{
						.ImageIndex = imageIndex,
						.CubeIndex  = ctx.UAV(cube),
						.FaceSize   = faceSize,
						.Rotation   = key.Rotation,
					});

					ctx.Dispatch(GroupCount(ctx, faceSize, 0), GroupCount(ctx, faceSize, 1), 6);

					// Every mip stays in UAV state: each one reads the last through its UAV
					if (!ctx.SetPipeline(kDownsample)) return;
					for (u32 mip = 1; mip < mipCount; ++mip)
					{
						const u32 size = faceSize >> mip;
						ctx.UAVBarrier(cube);
						ctx.SetRootConstants(DownsampleCubeRootConstants
						{
							.SourceIndex = ctx.UAV(cube, mip - 1),
							.DestIndex   = ctx.UAV(cube, mip),
							.DestSize    = size,
						});
						ctx.Dispatch(GroupCount(ctx, size, 0), GroupCount(ctx, size, 1), 6);
					}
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
				[this, key, cube, sh, faceSize, samples = std::min(faceSize, kSHSamplesPerEdge)](ComputeContext& ctx)
				{
					if (m_baked != key || !ctx.SetPipeline(kSHProject)) return;
					ctx.SetRootConstants(SHProjectRootConstants
					{
						.CubeIndex   = ctx.SRV(cube),
						.OutputIndex = ctx.UAV(sh),
						.SampleSize  = samples,
						.SampleMip   = u32(std::bit_width(faceSize) - std::bit_width(samples)),
					});
					ctx.Dispatch(1);
					m_projected = key;
				});
		}

		if (m_prefiltered != key)
		{
			graph.AddPass<ComputePass>("Prefilter Specular",
				[&](RGBuilder& b)
				{
					b.Read(cube);
					specular = b.Write(specular);
				},
				[this, key, cube, specular, faceSize, mipCount, specularSize, specularMips](ComputeContext& ctx)
				{
					if (m_baked != key || !ctx.SetPipeline(kPrefilter)) return;

					// Each mip only reads the environment cube, so no barriers between them
					for (u32 mip = 0; mip < specularMips; ++mip)
					{
						const u32 size = specularSize >> mip;
						ctx.SetRootConstants(PrefilterCubeRootConstants
						{
							.EnvironmentIndex = ctx.SRV(cube),
							.OutputIndex      = ctx.UAV(specular, mip),
							.OutputSize       = size,
							.SourceSize       = faceSize,
							.SourceMips       = mipCount,
							.Roughness        = f32(mip) / f32(std::max(specularMips - 1, 1u)),
						});
						ctx.Dispatch(GroupCount(ctx, size, 0), GroupCount(ctx, size, 1), 6);
					}
					m_prefiltered = key;
				});
		}

		graph.GetBlackboard().Add(EnvironmentMap
		{
			.Cube         = cube,
			.Specular     = specular,
			.IrradianceSH = sh,
			.Radiance     = sky.Data.Color * sky.Data.Intensity,
		});
	}
}
