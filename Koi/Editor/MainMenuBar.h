#pragma once
#include "Koi/Engine/Core/Types.h"
#include <string>

namespace koi::editor
{
	class AssetDatabase;
	class CommandRegistry;
	class EditorContext;
	class ImGuiLayer;
	class PanelManager;
	class PlaySession;
	class SceneFiles;
	class SceneGizmos;

	class MainMenuBar : public NonCopyable
	{
	public:
		MainMenuBar(EditorContext* ctx, ImGuiLayer& imgui);

		void Draw();
		void OpenNewSceneModal() { m_openNewScene = true; }

	private:
		void DrawPlayControls();
		void DrawOpenSceneMenu();
		void DrawNewSceneModal();

	private:
		EditorContext*   m_ctx      = nullptr;
		ImGuiLayer*      m_imgui    = nullptr;
		CommandRegistry* m_commands = nullptr;
		AssetDatabase*   m_database = nullptr;
		SceneGizmos*     m_gizmos   = nullptr;
		PanelManager*    m_panels   = nullptr;
		PlaySession*     m_play     = nullptr;
		SceneFiles*      m_scenes   = nullptr;
		std::string      m_newSceneName;
		bool             m_openNewScene = false;
	};
}
