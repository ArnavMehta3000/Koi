#pragma once
#include "Koi/Engine/Core/Types.h"
#include "Koi/Engine/RHI/Types.h"
#include "Koi/Engine/Runtime/Timer.h"
#include <filesystem>
#include <functional>
#include <memory>
#include <string_view>

namespace koi
{
	namespace fs = std::filesystem;

	class AppBase;
	class AssetRegistry;
	class ComponentRegistry;
	class IAppHost;
	class InputManager;
	class ObserverRegistry;
	class PrefabRegistry;
	class Renderer;
	class SystemRegistry;
	class Window;

	enum class PlayState : u8
	{
		Edit,
		Playing,
		Paused,
	};

	class Engine : public NonCopyable
	{
	public:
		struct Stats
		{
			f32 DeltaTime  = 0.0f;
			u32 FPS        = 0;
			u64 FrameCount = 0;
			f64 TotalTime  = 0.0;
		};

		struct Desc
		{
			GraphicsApi Api    = GraphicsApi::D3D12;
			bool D3DDebug      = false;
			bool GpuValidation = false;
			f64  Timeout       = 0.0;  // seconds until RequestExit, 0 = never
			fs::path SavedDir;  // machine output: <project>/.koi (editor) or <exe>/.koi
		};

	public:
		Engine() : Engine(Desc{}) {}
		explicit Engine(const Desc& desc);
		~Engine();

		[[nodiscard]] static constexpr std::string_view ToString(PlayState state)
		{
			switch (state)
			{
			case PlayState::Edit:    return "Edit";
			case PlayState::Playing: return "Playing";
			case PlayState::Paused:  return "Paused";
			default:                 return "<?>";
			}
		}

		void RunApp(IAppHost& host);

		// What game code calls to leave the game: exits, unless a handler (the editor's Stop) replaces that
		void QuitGame() { m_quitGameHandler ? m_quitGameHandler() : RequestExit(); }
		void SetQuitGameHandler(std::function<void()> handler) { m_quitGameHandler = std::move(handler); }

		[[nodiscard]] inline const Desc& GetDesc() const { return m_desc; }

		[[nodiscard]] inline Window&       GetWindow()       { return *m_window; }
		[[nodiscard]] inline const Window& GetWindow() const { return *m_window; }

		template <typename T> [[nodiscard]] T& GetSubsystem();
		template <typename T> [[nodiscard]] T& GetRegistry();

		// The game's app, also when the editor hosts it
		[[nodiscard]] AppBase& GetApp() { return *m_app; }

		[[nodiscard]] Stats GetStats() const;

		void SetPlayState(PlayState state);
		[[nodiscard]] inline PlayState GetPlayState() const { return m_playState; }
		[[nodiscard]] inline bool IsPlaying() const { return m_playState == PlayState::Playing; }

	private:
		void RequestExit() { m_isRunning = false; }
		void BeginFrame();
		void Tick(IAppHost& host);
		void EndFrame();
		void MainLoop(IAppHost& host);

	private:
		friend class AppBase;

		Desc                    m_desc;
		std::unique_ptr<Window> m_window;

		std::unique_ptr<ComponentRegistry> m_components;
		std::unique_ptr<SystemRegistry>    m_systems;
		std::unique_ptr<ObserverRegistry>  m_observers;
		std::unique_ptr<PrefabRegistry>    m_prefabs;

		// Systems below, init ordered, shutdown in reverse
		std::unique_ptr<InputManager>  m_input;
		std::unique_ptr<Renderer>      m_renderer;
		std::unique_ptr<AssetRegistry> m_assets;

		IAppHost* m_host = nullptr;  // valid for the duration of RunApp
		AppBase*  m_app  = nullptr;  // set by AppBase for its lifetime

		Timer     m_timer;
		bool      m_isRunning = true;
		PlayState m_playState = PlayState::Edit;

		std::function<void()> m_quitGameHandler;
	};

	template<> [[nodiscard]] InputManager&  Engine::GetSubsystem<InputManager>();
	template<> [[nodiscard]] Renderer&      Engine::GetSubsystem<Renderer>();
	template<> [[nodiscard]] AssetRegistry& Engine::GetSubsystem<AssetRegistry>();

	template<> [[nodiscard]] ComponentRegistry& Engine::GetRegistry<ComponentRegistry>();
	template<> [[nodiscard]] SystemRegistry&    Engine::GetRegistry<SystemRegistry>();
	template<> [[nodiscard]] ObserverRegistry&  Engine::GetRegistry<ObserverRegistry>();
	template<> [[nodiscard]] PrefabRegistry&    Engine::GetRegistry<PrefabRegistry>();

	// Set for the Engine's lifetime
	extern Engine* GEngine;
}
