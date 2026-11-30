#include "Koi/Engine/Graphics/RenderPasses/SkyPass.h"
#include "Koi/Engine/Content/Shaders/Interop/Sky.hlsli"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/Graphics/Camera.h"
#include "Koi/Engine/Graphics/RendererResources.h"
#include "Koi/Engine/Graphics/RenderScene.h"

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

	void SkyPass::Record(RenderGraph& graph, const RenderView& view, const RenderScene& scene)
	{
		ZoneScoped;
		RGBlackboard& bb = graph.GetBlackboard();

		SceneColor*           color = bb.TryGet<SceneColor>();
		SceneDepth*           depth = bb.TryGet<SceneDepth>();
		const EnvironmentMap* env   = bb.TryGet<EnvironmentMap>();
		if (!scene.GetSky() || !color || !depth || !env || !m_config.Resources) return;

		const RenderSky sky    = *scene.GetSky();
		const RGTexture cube   = env->Cube;
		const Camera&   camera = *view.Camera;

		graph.AddPass<RasterPass>("Sky",
			[&](RGBuilder& b)
			{
				b.Read(cube);
				color->Color = b.ColorTarget(color->Color);
				depth->Depth = b.DepthTarget(depth->Depth);
			},
			[this, sky, cube, &camera](RasterContext& ctx)
			{
				if (!ctx.SetPipeline(kSky)) return;

				ctx.SetRootConstants(SkyRootConstants
				{
					.InvViewProjection = camera.ViewProjection.Invert(),
					.CameraPosition    = camera.Position,
					.CubeIndex         = ctx.SRV(cube),
					.Radiance          = sky.Data.Color * sky.Data.Intensity,
					.SamplerIndex      = m_config.Resources->LinearClampSampler,
				});
				ctx.Draw(3);
			});
	}
}
