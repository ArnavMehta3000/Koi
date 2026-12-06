#include "Koi/Engine/Graphics/RenderPasses/DebugDrawPass.h"
#include "Koi/Engine/Core/Assert.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/RHI/Device.h"

namespace koi
{
	namespace
	{
		constexpr RasterPipeline kDebugLines
		{
			.VertexShader = "engine://Content/Shaders/DebugLineVS",
			.PixelShader  = "engine://Content/Shaders/DebugLinePS",
			.Rasterizer   = RasterizerDesc::CullNone(),
			.DepthStencil = DepthStencilDesc::Read(),
			.Topology     = D3D_PRIMITIVE_TOPOLOGY_LINELIST,
		};

		constexpr RasterPipeline kDebugOverlay
		{
			.VertexShader = "engine://Content/Shaders/DebugLineVS",
			.PixelShader  = "engine://Content/Shaders/DebugLinePS",
			.Rasterizer   = RasterizerDesc::CullNone(),
			.DepthStencil = DepthStencilDesc::None(),
			.Topology     = D3D_PRIMITIVE_TOPOLOGY_LINELIST,
		};
	}

	DebugDrawPass::DebugDrawPass(const Config& config)
		: m_config(config)
	{
		KOI_ASSERT(m_config.Device && m_config.Queue, "DebugDrawPass requires a device and a queue");

		m_vertexBuffer.Init(*m_config.Device, BufferUsage::Storage, 1024, "DebugVertex");
		m_overlayBuffer.Init(*m_config.Device, BufferUsage::Storage, 256, "DebugOverlayVertex");
	}

	void DebugDrawPass::Record(RenderGraph& graph, const RenderView& view, const RenderScene&)
	{
		ZoneScoped;
		RGBlackboard& bb = graph.GetBlackboard();

		DisplayColor* color = bb.TryGet<DisplayColor>();
		SceneDepth*   depth = bb.TryGet<SceneDepth>();
		if (!color || !view.Flags.Has(ViewFlags::DebugDraw)) return;

		graph.AddPass<RasterPass>("Debug Draw",
			[&](RGBuilder& b)
			{
				color->Color = b.ColorTarget(color->Color);
				if (depth)
				{
					depth->Depth = b.DepthTarget(depth->Depth);
				}
			},
			[this](RasterContext& ctx)
			{
				const u32 frameSlot = m_config.Device->GetFrameSlot();
				const auto DrawLines = [&](const DebugDrawQueue* queue, GpuFrameBuffer<DebugVertex>& buffer, const RasterPipeline& pipeline)
				{
					const std::span<const DebugVertex> vertices = queue ? queue->GetVertices() : std::span<const DebugVertex>();
					if (vertices.empty()) return;

					const DescriptorIndex vertexBufferIndex = buffer.Upload(frameSlot, vertices);
					if (vertexBufferIndex == INVALID_DESCRIPTOR || !ctx.SetPipeline(pipeline)) return;

					ctx.SetRootConstants(DebugDrawRootConstants{ .VertexBufferIndex = vertexBufferIndex });
					ctx.Draw(static_cast<u32>(vertices.size()));
				};

				DrawLines(m_config.Queue, m_vertexBuffer, kDebugLines);
				DrawLines(m_config.Overlay, m_overlayBuffer, kDebugOverlay);
			});
	}
}
