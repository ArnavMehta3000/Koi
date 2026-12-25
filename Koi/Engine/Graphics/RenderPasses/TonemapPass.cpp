#include "Koi/Engine/Graphics/RenderPasses/TonemapPass.h"
#include "Koi/Engine/Content/Shaders/Interop/PostProcess.hlsli"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/ECS/Components.h"
#include "Koi/Engine/Graphics/RenderScene.h"

namespace koi
{
	namespace
	{
		constexpr ComputePipeline kTonemap
		{
			.ComputeShader = "engine://Content/Shaders/tonemap.bento:cs_main",
		};
	}

	void TonemapPass::Record(RenderGraph& graph, const RenderView&, const RenderScene& renderScene)
	{
		ZoneScoped;
		RGBlackboard& bb = graph.GetBlackboard();

		const SceneColor* scene = bb.TryGet<SceneColor>();
		if (!scene) return;

		const PostProcess& post = renderScene.GetPostProcess();
		const Tonemapper op = post.Tonemap.Operator;

		const RGTexture   hdr  = scene->Color;
		const TextureDesc desc = graph.GetDesc(hdr);
		RGTexture output = graph.CreateTexture(TextureDesc{ .Width = desc.Width, .Height = desc.Height, .Format = Format::R8G8B8A8_UNORM }, "LDRColor");

		const ExposureData* exposureData = bb.TryGet<ExposureData>();
		const RGBuffer      exposure     = exposureData ? exposureData->Exposure : RGBuffer();

		graph.AddPass<ComputePass>("Tonemap",
			[&](RGBuilder& b)
			{
				b.Read(hdr);
				b.Read(exposure);
				output = b.Write(output);
			},
			[hdr, exposure, op, ldr = output, width = desc.Width, height = desc.Height](ComputeContext& ctx)
			{
				if (!ctx.SetPipeline(kTonemap)) return;
				ctx.SetBuffer(0, exposure);
				ctx.SetRootConstants(TonemapRootConstants
				{
					.HDRTextureIndex = ctx.SRV(hdr),
					.LDRTextureIndex = ctx.UAV(ldr),
					.HasExposure     = exposure ? 1u : 0u,
					.Operator        = op,
				});

				const auto& group = ctx.GetThreadGroup();
				ctx.Dispatch((width + group[0] - 1) / group[0], (height + group[1] - 1) / group[1]);
			});

		bb.Add(DisplayColor{ .Color = output });
	}
}
