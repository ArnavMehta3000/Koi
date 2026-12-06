#pragma once
#include "Koi/Engine/Graphics/RenderFeature.h"
#include "Koi/Engine/Graphics/DebugDraw.h"
#include "Koi/Engine/RHI/GpuFrameBuffer.h"

namespace koi
{
	class GfxDevice;

	class DebugDrawPass
	{
	public:
		struct Config
		{
			GfxDevice*            Device  = nullptr;
			const DebugDrawQueue* Queue   = nullptr;
			const DebugDrawQueue* Overlay = nullptr;  // optional, drawn on top
		};

		explicit DebugDrawPass(const Config& config);

		static constexpr std::string_view kName = "Debug Draw";

		// Always adds its pass: gizmos are queued after the graph is built
		void Record(RenderGraph& graph, const RenderView& view, const RenderScene& scene);

	private:
		Config                      m_config;
		GpuFrameBuffer<DebugVertex> m_vertexBuffer;
		GpuFrameBuffer<DebugVertex> m_overlayBuffer;
	};
}
