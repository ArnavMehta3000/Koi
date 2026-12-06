#include "Koi/Engine/Graphics/RenderPasses/SkyPass.h"
#include "Koi/Engine/Content/Shaders/Interop/Sky.hlsli"
#include "Koi/Engine/Diagnostics/Profiling.h"

namespace koi
{
	namespace
	{
		// SkyVS sits exactly on the far plane, so LESS_EQUAL passes only where depth is still cleared
		constexpr RasterPipeline kSky
		{
			.VertexShader = "engine://Content/Shaders/SkyVS",
			.PixelShader  = "engine://Content/Shaders/SkyPS",
			.Rasterizer   = RasterizerDesc::CullNone(),
			.Blend        = BlendTargetDesc::Opaque(),
			.DepthStencil = DepthStencilDesc::Read(),
		};
	}

	void SkyPass::Record(RenderGraph& graph, const RenderView&, const RenderScene&)
	{
		ZoneScoped;
		RGBlackboard& bb = graph.GetBlackboard();

		SceneColor*           color = bb.TryGet<SceneColor>();
		SceneDepth*           depth = bb.TryGet<SceneDepth>();
		const EnvironmentMap* env   = bb.TryGet<EnvironmentMap>();
		if (!color || !depth || !env) return;

		const RGTexture cube     = env->Cube;
		const Vector3   radiance = env->Radiance;

		graph.AddPass<RasterPass>("Sky",
			[&](RGBuilder& b)
			{
				b.Read(cube);
				color->Color = b.ColorTarget(color->Color);
				depth->Depth = b.DepthTarget(depth->Depth);
			},
			[cube, radiance](RasterContext& ctx)
			{
				if (!ctx.SetPipeline(kSky)) return;

				ctx.SetRootConstants(SkyRootConstants
				{
					.Radiance  = radiance,
					.CubeIndex = ctx.SRV(cube),
				});
				ctx.Draw(3);
			});
	}
}
