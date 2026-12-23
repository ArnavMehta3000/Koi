#include "Koi/Engine/Graphics/RenderPasses/LightingPass.h"
#include "Koi/Engine/Graphics/RenderScene.h"
#include "Koi/Engine/Core/Assert.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/ECS/Components.h"
#include "Koi/Engine/Graphics/RenderScene.h"
#include "Koi/Engine/RHI/Device.h"

namespace koi
{
	namespace
	{
		constexpr RasterPipeline kLighting
		{
			.VertexShader = "engine://Content/Shaders/LightingVS",
			.PixelShader  = "engine://Content/Shaders/LightingPS",
			.Rasterizer   = RasterizerDesc::CullNone(),
			.Blend        = BlendTargetDesc::Additive(),  // over the emissive
			.DepthStencil = DepthStencilDesc::None(),
		};
	}

	LightingPass::LightingPass(const Config& config)
		: m_config(config)
	{
		ZoneScoped;
		KOI_ASSERT(m_config.Device, "LightingPass requires a valid GfxDevice");

		m_lightBuffer.Init(*m_config.Device, BufferUsage::Storage, 16, "GPULight");
	}

	void LightingPass::Record(RenderGraph& graph, const RenderView&, const RenderScene& scene)
	{
		ZoneScoped;
		RGBlackboard& bb = graph.GetBlackboard();

		const GBufferData* gbufferData = bb.TryGet<GBufferData>();
		const SceneDepth*  sceneDepth  = bb.TryGet<SceneDepth>();
		if (!gbufferData || !sceneDepth) return;

		const GBufferData gbuffer = *gbufferData;
		const RGTexture   depth   = sceneDepth->Depth;
		const ShadowData  shadow  = bb.Has<ShadowData>() ? bb.Get<ShadowData>() : ShadowData{};

		SceneColor* sceneColor = bb.TryGet<SceneColor>();
		if (!sceneColor) return;
		RGTexture hdr = sceneColor->Color;  // From GBuffer

		const EnvironmentMap env = bb.Has<EnvironmentMap>() ? bb.Get<EnvironmentMap>() : EnvironmentMap{};

		graph.AddPass<RasterPass>("Lighting",
			[&](RGBuilder& b)
			{
				b.Read(gbuffer.Albedo);
				b.Read(gbuffer.Normals);
				b.Read(gbuffer.Material);
				b.Read(depth);
				b.Read(shadow.ShadowMap);
				b.Read(env.IrradianceSH);
				b.Read(env.Specular);
				hdr = b.ColorTarget(hdr);
			},
			[this, &scene, gbuffer, depth, shadow, env, specularMips = env.Specular ? graph.GetDesc(env.Specular).MipLevels : 0](RasterContext& ctx)
			{
				GfxDevice& device   = *m_config.Device;
				const u32 frameSlot = device.GetFrameSlot();

				GatherLights(scene, shadow.LightViewProjection, ctx.SRV(shadow.ShadowMap));
				if ((m_lights.empty() && !env.Specular) || !ctx.SetPipeline(kLighting)) return;

				ctx.SetBuffer(0, m_lightBuffer.Upload(frameSlot, std::span<const GPULight>(m_lights)));
				ctx.SetBuffer(1, env.IrradianceSH);
				ctx.SetRootConstants(LightingRootConstants
				{
					.SkyRadiance       = env.Radiance,
					.SpecularCubeIndex = ctx.SRV(env.Specular),
					.SpecularMips      = specularMips,
					.AlbedoIndex       = ctx.SRV(gbuffer.Albedo),
					.NormalIndex       = ctx.SRV(gbuffer.Normals),
					.MaterialIndex     = ctx.SRV(gbuffer.Material),
					.DepthIndex        = ctx.SRV(depth),
					.LightCount        = static_cast<u32>(m_lights.size()),
				});
				ctx.Draw(3);
			});

		sceneColor->Color = hdr;
	}

	void LightingPass::GatherLights(const RenderScene& scene, const Matrix& lightViewProjection, DescriptorIndex shadowMapIndex)
	{
		ZoneScoped;
		m_lights.clear();

		for (const RenderLight& entry : scene.GetLights())
		{
			const Light& light = entry.Data;

			// ShadowPass picks its caster with the same rule, so the first match here is
			// the light its map was rendered from
			const bool shadowed = shadowMapIndex != INVALID_DESCRIPTOR
				&& light.CastsShadows
				&& light.Type == LightType::Directional;

			// Directional lights use the entity's forward, point lights use its position
			m_lights.push_back(GPULight
			{
				.Position       = entry.Position,
				.Type           = light.Type,
				.Direction      = entry.Direction,
				.Range          = light.Range,
				.Color          = light.Color,
				.Intensity      = light.Intensity,
				.ShadowMatrix   = shadowed ? lightViewProjection : Matrix::Identity,
				.ShadowMapIndex = shadowed ? shadowMapIndex : INVALID_DESCRIPTOR,
				.ShadowBias     = light.ShadowBias,
			});

			if (shadowed) shadowMapIndex = INVALID_DESCRIPTOR;  // one shadowed light per frame
		}
	}
}
