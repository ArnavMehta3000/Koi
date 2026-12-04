#include "Koi/Engine/Graphics/RenderPasses/SkyPass.h"
#include "Koi/Engine/Content/Shaders/Interop/Sky.hlsli"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/Graphics/Camera.h"
#include "Koi/Engine/Graphics/RendererResources.h"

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

	void SkyPass::Record(RenderGraph& graph, const RenderView& view, const RenderScene&)
	{
		ZoneScoped;
		RGBlackboard& bb = graph.GetBlackboard();

		SceneColor*           color = bb.TryGet<SceneColor>();
		SceneDepth*           depth = bb.TryGet<SceneDepth>();
		const EnvironmentMap* env   = bb.TryGet<EnvironmentMap>();
		if (!color || !depth || !env || !m_config.Resources) return;

		const RGTexture cube     = env->Cube;
		const Vector3   radiance = env->Radiance;
		const Camera&   camera   = *view.Camera;

		graph.AddPass<RasterPass>("Sky",
			[&](RGBuilder& b)
			{
				b.Read(cube);
				color->Color = b.ColorTarget(color->Color);
				depth->Depth = b.DepthTarget(depth->Depth);
			},
			[this, cube, radiance, &camera](RasterContext& ctx)
			{
				if (!ctx.SetPipeline(kSky)) return;

				ctx.SetRootConstants(SkyRootConstants
				{
					.InvViewProjection = camera.ViewProjection.Invert(),
					.CameraPosition    = camera.Position,
					.CubeIndex         = ctx.SRV(cube),
					.Radiance          = radiance,
					.SamplerIndex      = m_config.Resources->LinearClampSampler,
				});
				ctx.Draw(3);
			});
	}
}
