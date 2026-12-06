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

namespace toml { inline namespace v3 { class table; } }

namespace koi
{
	class CommandList;
}

namespace koi::editor
{
	namespace fs = std::filesystem;

	class CommandRegistry;
	class ImportQueue;
	class PanelManager;
	class PlaySession;
	class SceneFiles;
	class Toasts;
	class UndoStack;
	class SceneViewport;

	struct EditorConfig
	{
		fs::path EngineSource;   // <repo>/Koi/Engine
		fs::path ProjectSource;  // game source root (contains the .toml)
		fs::path ProjectFile;    // project TOML in use
		fs::path CookedOutput;   // <project>/.koi/Cooked
	};

	// For debug lines
	struct GizmoOptions
	{
		bool SelectionBounds = true;
		bool Lights          = true;
		bool CameraFrustum   = false;
		bool ShadowVolume    = false;
		bool Skeletons       = true;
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

		void DrawMenuBar();
		void DrawPlayControls();
		void DrawGizmoMenu();
		void DrawOpenSceneMenu();
		void DrawNewSceneModal();
		void SaveScene();
		void Cook();

		void QueueGizmos();
		void DrawSelectionBounds();
		void DrawLightGizmos();
		void DrawCameraFrustum();
		void DrawShadowVolume();
		void DrawSkeletons();

		// Per-project editor state in <project>/.koi/Editor.toml, one [panels.<Name>] table per panel
		[[nodiscard]] fs::path EditorStatePath() const;
		[[nodiscard]] toml::table ReadEditorState() const;
		void LoadEditorState(const toml::table& state);
		void ReopenLastScene(const toml::table& state);
		void SaveEditorState() const;

	private:
		using EdExtensions = std::vector<std::unique_ptr<EditorExtension>>;

		std::unique_ptr<AppBase> m_game;
		EditorConfig             m_config{};
		AppCreateDesc            m_desc;
		EditorContext            m_context;
		EdExtensions             m_extensions;
		ImGuiLayer               m_imgui;
		StatusBar                m_statusBar;
		GizmoOptions             m_gizmos{};
		std::optional<bool>      m_pendingShaderReload;  // true rebuilds all
		bool                     m_pendingCook = false;
		bool                     m_pendingStop = false;  // the game quit; stopped once its tick is done
		std::string              m_newSceneName;
		bool                     m_openNewScene = false;

		// Owned by m_context, cached for access
		PanelManager*    m_panels        = nullptr;
		CommandRegistry* m_commands      = nullptr;
		ImportQueue*     m_importQueue   = nullptr;
		PlaySession*     m_play          = nullptr;
		SceneFiles*      m_scenes        = nullptr;
		Toasts*          m_toasts        = nullptr;
		UndoStack*       m_undo          = nullptr;
		SceneViewport*   m_viewportPanel = nullptr;
	};
}
