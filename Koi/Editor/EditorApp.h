#pragma once
#include "Koi/Editor/Core/EditorContext.h"
#include "Koi/Editor/Core/EditorExtension.h"
#include "Koi/Editor/ImGui/ImGuiLayer.h"
#include "Koi/Editor/StatusBar.h"
#include "Koi/Engine/Graphics/RendererOverlay.h"
#include "Koi/Engine/Graphics/RenderView.h"
#include "Koi/Engine/Runtime/AppBase.h"
#include "Koi/Engine/Runtime/AppHost.h"
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace koi
{
	class CommandList;
}

namespace koi::editor
{
	namespace fs = std::filesystem;

	class MainMenuBar;
	class SceneViewport;

	struct EditorConfig
	{
		fs::path EngineSource;   // <repo>/Koi/Engine
		fs::path ProjectSource;  // game source root (contains the .toml)
		fs::path ProjectFile;    // project TOML in use
		fs::path CookedOutput;   // <project>/.koi/Cooked
		fs::path StateFile;      // <project>/.koi/Editor.toml
	};

	class EditorApp
		: public NonCopyable
		, public IAppHost
		, public IRendererOverlay
	{
	public:
		EditorApp(std::unique_ptr<AppBase> game, EditorConfig config);
		~EditorApp() override;

		[[nodiscard]] const AppCreateDesc& GetDesc() const override;
		void SetWindow(Window& window) override;
		[[nodiscard]] bool StartsInPlayMode() const override { return false; }
		void HostInit() override;
		void HostTick(f32 dt) override;
		void HostRender() override;
		void HostShutdown() override;
		void HostBeginPlay() override;
		void HostEndPlay() override;

		void OnOverlayRender(CommandList& cmd) override;

	private:
		void Setup();
		void RegisterCommands();
		void StartExtensions();
		void ShutdownExtensions();

		void Cook();

		void SaveState() const;

	private:
		using EdExtensions = std::vector<std::unique_ptr<EditorExtension>>;

		std::unique_ptr<AppBase> m_game;
		EditorConfig             m_config{};
		AppCreateDesc            m_desc;
		EditorContext            m_context;
		EdExtensions             m_extensions;
		ImGuiLayer               m_imgui;
		StatusBar                m_statusBar;
		std::unique_ptr<MainMenuBar> m_menuBar;
		std::optional<bool>      m_pendingShaderReload;  // true rebuilds all
		bool                     m_pendingCook = false;
		bool                     m_pendingStop = false;  // the game quit; stopped once its tick is done

		// Owned by m_context, cached for access
		PanelManager*    m_panels        = nullptr;
		CommandRegistry* m_commands      = nullptr;
		ImportQueue*     m_importQueue   = nullptr;
		SceneGizmos*     m_gizmos        = nullptr;
		PlaySession*     m_play          = nullptr;
		SceneFiles*      m_scenes        = nullptr;
		Toasts*          m_toasts        = nullptr;
		UndoStack*       m_undo          = nullptr;
		SceneViewport*   m_viewportPanel = nullptr;
	};
}
