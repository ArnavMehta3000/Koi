#include "Koi/Engine/Graphics/RenderPasses/GridPass.h"
#include "Koi/Engine/Diagnostics/Profiling.h"

namespace koi
{
	namespace
	{
		// The pixel shader writes SV_Depth, so it depth-tests without writing
		constexpr RasterPipeline kGrid
		{
			.VertexShader = "engine://Content/Shaders/GridVS",
			.PixelShader  = "engine://Content/Shaders/GridPS",
			.Rasterizer   = RasterizerDesc::CullNone(),
			.Blend        = BlendTargetDesc::AlphaBlend(),
			.DepthStencil = DepthStencilDesc::Read(),
		};
	}

	void GridPass::Record(RenderGraph& graph, const RenderView& view, const RenderScene&)
	{
		ZoneScoped;
		RGBlackboard& bb = graph.GetBlackboard();

		DisplayColor* color = bb.TryGet<DisplayColor>();
		SceneDepth*   depth = bb.TryGet<SceneDepth>();
		if (!m_settings.Enabled || !view.Flags.Has(ViewFlags::Grid) || !color || !depth) return;

		graph.AddPass<RasterPass>("Grid",
			[&](RGBuilder& b)
			{
				color->Color = b.ColorTarget(color->Color);
				depth->Depth = b.DepthTarget(depth->Depth);
			},
			[this](RasterContext& ctx)
			{
				if (!ctx.SetPipeline(kGrid)) return;

				ctx.SetRootConstants(GridRootConstants
				{
					.ThinColor      = m_settings.ThinColor,
					.ThickColor     = m_settings.ThickColor,
					.AxisXColor     = m_settings.AxisXColor,
					.AxisZColor     = m_settings.AxisZColor,
					.CellSize       = m_settings.CellSize,
					.ThickEvery     = m_settings.ThickEvery,
					.FadeStart      = m_settings.FadeStart,
					.FadeEnd        = m_settings.FadeEnd,
					.MajorLineWidth = m_settings.MajorLineWidth,
				});
				ctx.Draw(3);
			});
	}
}
