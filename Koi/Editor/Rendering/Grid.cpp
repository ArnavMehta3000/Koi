#include "Koi/Editor/Rendering/Grid.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/Graphics/Renderer.h"
#include "Koi/Engine/Graphics/RenderPasses/TonemapPass.h"
#include "Koi/Engine/Runtime/Engine.h"

namespace koi::editor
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
		if (!m_settings->Enabled || !view.Flags.Has(ViewFlags::Grid) || !color || !depth) return;

		graph.AddPass<RasterPass>("Grid",
			[&](RGBuilder& b)
			{
				color->Color = b.ColorTarget(color->Color);
				depth->Depth = b.DepthTarget(depth->Depth);
			},
			[s = *m_settings](RasterContext& ctx)
			{
				if (!ctx.SetPipeline(kGrid)) return;

				ctx.SetRootConstants(GridRootConstants
				{
					.ThinColor      = s.ThinColor,
					.ThickColor     = s.ThickColor,
					.AxisXColor     = s.AxisXColor,
					.AxisZColor     = s.AxisZColor,
					.CellSize       = s.CellSize,
					.ThickEvery     = s.ThickEvery,
					.FadeStart      = s.FadeStart,
					.FadeEnd        = s.FadeEnd,
					.MajorLineWidth = s.MajorLineWidth,
				});
				ctx.Draw(3);
			});
	}

	Grid::Grid()
		: m_renderer(&Engine::Get().GetSubsystem<Renderer>())
	{
		// Over the tonemapped image; debug lines sit before the blit, so over this
		m_extension = m_renderer->AddViewExtension<After<TonemapPass>>(GridPass::kName, [this](FeatureList& features)
		{
			features.Add<GridPass>(&m_settings);
		});
	}

	Grid::~Grid()
	{
		m_renderer->RemoveViewExtension(m_extension);
	}
}
