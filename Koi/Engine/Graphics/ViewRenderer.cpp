#include "Koi/Engine/Graphics/ViewRenderer.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/Graphics/Camera.h"
#include "Koi/Engine/Graphics/Renderer.h"
#include "Koi/Engine/Graphics/RenderView.h"
#include "Koi/Engine/RHI/Device.h"
#include "Koi/Engine/Graphics/TargetCapture.h"
#include "Koi/Engine/Logging/Logger.h"
#include "Koi/Engine/Runtime/Engine.h"
#include <algorithm>

namespace koi
{
	ViewRenderer::ViewRenderer(Renderer& renderer, std::string_view name, std::string_view pipeline)
		: m_renderer(&renderer)
		, m_name(name)
	{
		m_graph.Init(renderer.GetDevice(), renderer.GetPipelineCache());
		m_viewConstants.Init(renderer.GetDevice(), BufferUsage::Constant, 1, "ViewConstants");
		SetPipeline(pipeline);
	}

	ViewRenderer::~ViewRenderer()
	{
		m_renderer->Dequeue(*this);
		m_renderer->GetDevice().WaitForIdle();  // the GPU may still read this graph's transients
		m_features.Clear();
		m_graph.Shutdown();
		m_viewConstants.Shutdown();
	}

	void ViewRenderer::SetPipeline(std::string_view pipeline)
	{
		ZoneScoped;

		const Renderer::PipelineBuildFunc build = m_renderer->FindPipeline(pipeline);
		if (!build)
		{
			KOI_LOG(Render, Error, "No render pipeline named '{}'", pipeline);
			return;
		}

		const std::string_view action = m_pipeline.empty() ? "built" : m_pipeline == pipeline ? "rebuilt (view extensions changed)" : "switched to";
		if (!m_pipeline.empty())
		{
			m_renderer->Dequeue(*this);
			m_renderer->GetDevice().WaitForIdle();
			m_graph.Reset();  // its callbacks point into the features about to go
			m_features.Clear();
		}

		m_pipeline = std::string(pipeline);
		m_extensionGeneration = m_renderer->GetViewExtensionGeneration();
		build(*m_renderer, m_features);
		m_renderer->ApplyViewExtensions(m_features, m_pipeline);
		KOI_LOG(Render, Debug, "View '{}' {} pipeline '{}': {}", m_name, action, m_pipeline, m_features.Names());
	}

	void ViewRenderer::Submit(const RenderView& view, const RenderScene& scene)
	{
		KOI_SCOPE("Render Setup");
		m_graph.Reset();
		if (!view.Camera) return;

		if (m_extensionGeneration != m_renderer->GetViewExtensionGeneration())
		{
			const std::string pipeline = m_pipeline;
			SetPipeline(pipeline);
		}

		m_output = view.Target.ResolvedColorBuffer;
		UploadViewConstants(view);
		m_features.Record(m_graph, view, scene);
		m_renderer->Enqueue(*this);
	}

	void ViewRenderer::UploadViewConstants(const RenderView& view)
	{
		const Camera&        camera = *view.Camera;
		const Engine::Stats  stats  = Engine::Get().GetStats();
		GfxDevice&           device = m_renderer->GetDevice();
		const u32            slot   = device.GetFrameSlot();

		const f32 width  = static_cast<f32>(std::max(view.Target.Width,  1u));
		const f32 height = static_cast<f32>(std::max(view.Target.Height, 1u));

		// Populate (view constants) what we can here, then aim the rest
		ViewConstants c
		{
			.Time                = static_cast<f32>(stats.TotalTime),
			.DeltaTime           = stats.DeltaTime,
			.FrameIndex          = static_cast<u32>(device.GetCurrentFrameIndex()),
			.MaterialBufferIndex = m_renderer->GetMaterialTable().Upload(slot),
		};
		ViewData::Aim(c, camera.View, camera.Projection, Vector2(width, height), camera.Near, camera.Far);

		m_viewConstants.Upload(slot, c);
		m_graph.SetViewConstants(m_viewConstants.GetGPUAddress(slot));
		m_graph.GetBlackboard().Add(ViewData{ .Constants = c });
	}

	void ViewRenderer::SetCapture(TargetCapture* capture)
	{
		m_capture = capture;
		m_graph.SetObserver(capture);
	}

	void ViewRenderer::Execute(CommandList& cmd)
	{
		m_graph.Execute(cmd);
	}
}
