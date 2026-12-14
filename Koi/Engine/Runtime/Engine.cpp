#include "Koi/Engine/Runtime/Engine.h"
#include "Koi/Engine/Resources/AssetRegistry.h"
#include "Koi/Engine/Core/Assert.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/ECS/ComponentRegistry.h"
#include "Koi/Engine/ECS/ObserverRegistry.h"
#include "Koi/Engine/ECS/PrefabRegistry.h"
#include "Koi/Engine/ECS/SystemRegistry.h"
#include "Koi/Engine/Graphics/Renderer.h"
#include "Koi/Engine/RHI/Device.h"
#include "Koi/Engine/Platform/InputManager.h"
#include "Koi/Engine/Platform/Window.h"
#include "Koi/Engine/Runtime/AppBase.h"
#include "Koi/Engine/Runtime/AppHost.h"
#include <chrono>

namespace koi
{
	template<> InputManager&  Engine::GetSubsystem<InputManager>()  { return *m_input;    }
	template<> Renderer&      Engine::GetSubsystem<Renderer>()      { return *m_renderer; }
	template<> AssetRegistry& Engine::GetSubsystem<AssetRegistry>() { return *m_assets;   }

	template<> ComponentRegistry& Engine::GetRegistry<ComponentRegistry>() { return *m_components; }
	template<> SystemRegistry&    Engine::GetRegistry<SystemRegistry>()    { return *m_systems;    }
	template<> ObserverRegistry&  Engine::GetRegistry<ObserverRegistry>()  { return *m_observers;  }
	template<> PrefabRegistry&    Engine::GetRegistry<PrefabRegistry>()    { return *m_prefabs;    }

	namespace
	{
		void Timed(std::string_view what, auto&& func)
		{
			const auto start = std::chrono::steady_clock::now();
			func();
			const f64 ms = std::chrono::duration<f64, std::milli>(std::chrono::steady_clock::now() - start).count();
			KOI_LOG(Engine, Debug, "{} in {:.1f} ms", what, ms);
		}
	}

	Engine* GEngine = nullptr;

	Engine& Engine::Get()
	{
		return *GEngine;
	}

	Engine::Engine(const Desc& desc)
		: m_desc(desc)
		, m_components(std::make_unique<ComponentRegistry>())
		, m_systems(std::make_unique<SystemRegistry>())
		, m_observers(std::make_unique<ObserverRegistry>())
		, m_prefabs(std::make_unique<PrefabRegistry>())
	{
		ZoneScoped;

		KOI_ASSERT(GEngine == nullptr, "Engine already initialized");
		GEngine = this;

		KOI_LOG(Engine, Debug, "Engine initializing");

		m_input = std::make_unique<InputManager>();
		Timed("Created the renderer", [&] { m_renderer = std::make_unique<Renderer>(); });
		m_assets = std::make_unique<AssetRegistry>();

		m_components->RegisterEngineComponents();
	}

	Engine::~Engine()
	{
		ZoneScoped;

		// Runs here, not at the end of RunApp: the host outlives RunApp and releases GPU
		// resources in its own destructor, so the device has to still be alive for it
		m_assets->Shutdown(m_renderer->GetDevice());
		m_assets.reset();
		m_renderer.reset();
		m_input.reset();
		KOI_LOG(Engine, Debug, "Engine subsystems shut down");

		m_window.reset();
		KOI_LOG(Engine, Debug, "Engine shut down after {:.4f}s ({} frames)", GetStats().TotalTime, GetStats().FrameCount);

		GEngine = nullptr;
	}

	void Engine::RunApp(IAppHost& host)
	{
		const AppCreateDesc& desc = host.GetDesc();
		const WindowDesc& mainWndDesc = desc.WindowDesc;

		m_window = std::make_unique<Window>(mainWndDesc);
		Window& window = *m_window;

		host.SetWindow(window);

		Timed("Initialized input",    [&] { m_input->Init(window, desc.Input); });
		Timed("Initialized renderer", [&] { m_renderer->Init(window, mainWndDesc.VSync); });
		Timed("Initialized assets",   [&] { m_assets->Init(); });

		window.SetCloseCallback([this]() { RequestExit(); });

		// Init application
		m_host = &host;
		Timed("Initialized the application", [&] { host.HostInit(); });

		KOI_LOG(Engine, Debug, "Entering main loop");

		if (host.StartsInPlayMode())
		{
			SetPlayState(PlayState::Playing);
		}

		MainLoop(host);
		KOI_LOG(Engine, Debug, "Exited main loop");

		SetPlayState(PlayState::Edit);  // fires HostEndPlay when we exit mid-play
		host.HostShutdown();

		m_host = nullptr;
	}

	void Engine::SetPlayState(PlayState state)
	{
		if (state == m_playState) return;

		// Pause/Resume stay inside play mode, so only the Edit boundary is a transition
		const bool wasInPlay = m_playState != PlayState::Edit;
		const bool nowInPlay = state != PlayState::Edit;

		KOI_LOG(Engine, Debug, "Play state: {} -> {}", ToString(m_playState), ToString(state));
		m_playState = state;

		if (!m_host) return;

		if (!wasInPlay && nowInPlay)
			m_host->HostBeginPlay();
		else if (wasInPlay && !nowInPlay)
			m_host->HostEndPlay();
	}

	Engine::Stats Engine::GetStats() const
	{
		return Stats
		{
			.DeltaTime  = m_timer.GetDeltaTime(),
			.FPS        = m_timer.GetFPS(),
			.FrameCount = m_timer.GetFrameCount(),
			.TotalTime  = m_timer.GetTotalTime(),
		};
	}

	void Engine::BeginFrame()
	{
		ZoneScoped;
		{
			KOI_SCOPE("Input");
			m_input->BeginFrame(IsPlaying());
			Window::PollEvents();
		}
		GetSubsystem<Renderer>().BeginFrame();
	}

	void Engine::Tick(IAppHost& host)
	{
		ZoneScoped;
		m_timer.Tick();
		host.HostTick(m_timer.GetDeltaTime());
		host.HostRender();
	}

	void Engine::EndFrame()
	{
		ZoneScoped;
		Renderer& renderer = GetSubsystem<Renderer>();
		renderer.EndFrame();
		GetSubsystem<AssetRegistry>().Collect(renderer.GetDevice());
	}

	void Engine::MainLoop(IAppHost& host)
	{
		m_timer.Reset();

		while (m_isRunning)
		{
			FrameStats::NewFrame();
			BeginFrame();
			Tick(host);
			EndFrame();
			FrameMark;

			if (m_desc.Timeout > 0.0 && m_timer.GetTotalTime() >= m_desc.Timeout)
			{
				KOI_LOG(Engine, Info, "--timeout {}s reached, exiting", m_desc.Timeout);
				RequestExit();
			}
		}
	}
}
