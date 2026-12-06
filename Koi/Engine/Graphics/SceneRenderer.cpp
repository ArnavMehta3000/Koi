#include "Koi/Engine/Graphics/SceneRenderer.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/Graphics/Camera.h"
#include "Koi/Engine/Graphics/Renderer.h"
#include "Koi/Engine/Graphics/RenderView.h"
#include "Koi/Engine/RHI/Device.h"
#include "Koi/Engine/Graphics/TargetCapture.h"
#include "Koi/Engine/Logging/Logger.h"
#include "Koi/Engine/RHI/CommandList.h"
#include "Koi/Engine/Runtime/Engine.h"
#include <algorithm>

namespace koi
{
	SceneRenderer::SceneRenderer(Renderer& renderer, std::string_view pipeline)
		: m_renderer(&renderer)
	{
		m_graph.Init(renderer.GetDevice(), renderer.GetPipelineCache());
		m_viewConstants.Init(renderer.GetDevice(), BufferUsage::Constant, 1, "ViewConstants");
		SetPipeline(pipeline);
	}

	SceneRenderer::~SceneRenderer()
	{
		m_renderer->Dequeue(*this);
		m_renderer->GetDevice().WaitForIdle();  // the GPU may still read this graph's transients
		m_features.Clear();
		m_graph.Shutdown();
		m_viewConstants.Shutdown();
	}

	void SceneRenderer::SetPipeline(std::string_view pipeline)
	{
		ZoneScoped;

		const Renderer::PipelineBuildFunc build = m_renderer->FindPipeline(pipeline);
		if (!build)
		{
			KOI_LOG(Render, Error, "No render pipeline named '{}'", pipeline);
			return;
		}

		if (!m_pipeline.empty())
		{
			m_renderer->Dequeue(*this);
			m_renderer->GetDevice().WaitForIdle();
			m_graph.Reset();  // its callbacks point into the features about to go
			m_features.Clear();
		}

		m_pipeline = std::string(pipeline);
		build(*m_renderer, m_features);
		KOI_LOG(Render, Debug, "Built pipeline '{}': {}", m_pipeline, m_features.Names());
	}

	void SceneRenderer::Submit(const RenderView& view, const RenderScene& scene)
	{
		KOI_SCOPE("Render Setup");
		m_graph.Reset();
		if (!view.Camera) return;

		if (m_capture)
		{
			m_capture->SetDepthPlanes(view.Camera->Near, view.Camera->Far);
		}
		m_output = view.Target.ResolvedColorBuffer;
		UploadViewConstants(view);
		m_features.Record(m_graph, view, scene);
		m_renderer->Enqueue(*this);
	}

	void SceneRenderer::UploadViewConstants(const RenderView& view)
	{
		const Camera&        camera = *view.Camera;
		const Engine::Stats  stats  = Engine::Get().GetStats();
		GfxDevice&           device = m_renderer->GetDevice();
		const u32            slot   = device.GetFrameSlot();

		const f32 width  = static_cast<f32>(std::max(view.Target.Width,  1u));
		const f32 height = static_cast<f32>(std::max(view.Target.Height, 1u));

		m_viewConstants.Upload(slot, ViewConstants
		{
			.View                = camera.View,
			.Projection          = camera.Projection,
			.ViewProjection      = camera.ViewProjection,
			.InvView             = camera.View.Invert(),
			.InvProjection       = camera.Projection.Invert(),
			.InvViewProjection   = camera.ViewProjection.Invert(),
			.CameraPosition      = camera.Position,
			.Time                = static_cast<f32>(stats.TotalTime),
			.CameraForward       = camera.Forward,
			.DeltaTime           = stats.DeltaTime,
			.TargetSize          = Vector2(width, height),
			.InvTargetSize       = Vector2(1.0f / width, 1.0f / height),
			.NearZ               = camera.Near,
			.FarZ                = camera.Far,
			.FrameIndex          = static_cast<u32>(device.GetCurrentFrameIndex()),
			.MaterialBufferIndex = m_renderer->GetMaterialTable().Upload(slot),
		});
	}

	void SceneRenderer::SetCapture(TargetCapture* capture)
	{
		m_capture = capture;
		m_graph.SetObserver(capture);
	}

	void SceneRenderer::Execute(CommandList& cmd)
	{
		cmd.SetViewConstants(m_viewConstants.GetGPUAddress(m_renderer->GetDevice().GetFrameSlot()));
		m_graph.Execute(cmd);
	}
}
