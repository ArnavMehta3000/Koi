#include "Koi/Editor/MainMenuBar.h"

#include "Koi/Editor/Assets/AssetDatabase.h"
#include "Koi/Editor/Core/CommandRegistry.h"
#include "Koi/Editor/Core/EditorContext.h"
#include "Koi/Editor/Core/PanelManager.h"
#include "Koi/Editor/ImGui/EditorPalette.h"
#include "Koi/Editor/ImGui/ImGuiLayer.h"
#include "Koi/Editor/PlaySession.h"
#include "Koi/Editor/Rendering/SceneGizmos.h"
#include "Koi/Editor/SceneFiles.h"
#include "Koi/Editor/UI/UI.h"
#include "Koi/Engine/ECS/World.h"
#include "Koi/Engine/Runtime/AppBase.h"
#include "Koi/Engine/Runtime/Engine.h"

#include <format>
#include <IconsFontAwesome6.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <utility>

namespace koi::editor
{
	MainMenuBar::MainMenuBar(EditorContext* ctx, ImGuiLayer& imgui)
		: m_ctx(ctx)
		, m_imgui(&imgui)
		, m_commands(ctx->Get<CommandRegistry>())
		, m_database(ctx->Get<AssetDatabase>())
		, m_gizmos(ctx->Get<SceneGizmos>())
		, m_panels(ctx->Get<PanelManager>())
		, m_play(ctx->Get<PlaySession>())
		, m_scenes(ctx->Get<SceneFiles>())
	{
	}

	void MainMenuBar::Draw()
	{
		if (!ImGui::BeginMainMenuBar()) return;

		if (ImGui::BeginMenu("File"))
		{
			m_commands->MenuItem("file.new_scene");
			DrawOpenSceneMenu();
			m_commands->MenuItem("file.save");
			m_commands->MenuItem("file.cook");
			ImGui::Separator();
			m_commands->MenuItem("file.exit");
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Edit"))
		{
			m_commands->MenuItem("edit.undo");
			m_commands->MenuItem("edit.redo");
			ImGui::EndMenu();
		}

		ImGui::Separator();

		if (ImGui::BeginMenu("View"))
		{
			m_panels->DrawMenuItems();
			ImGui::Separator();
			m_gizmos->DrawMenu();
			ImGui::Separator();
			m_imgui->DrawAppearanceMenu();
			ImGui::Separator();
			m_commands->MenuItem("palette.open");
			m_commands->MenuItem("view.screenshot");
			ImGui::EndMenu();
		}

		DrawPlayControls();
		ImGui::EndMainMenuBar();

		DrawNewSceneModal();
	}

	void MainMenuBar::DrawOpenSceneMenu()
	{
		if (!ImGui::BeginMenu(ICON_FA_FOLDER_OPEN "  Open Scene", GEngine->GetPlayState() == PlayState::Edit)) return;

		const std::string& current = m_ctx->GetGame()->GetWorld().GetSourcePath();
		for (const AssetEntry& entry : m_database->All())
		{
			if (entry.Kind != AssetKind::Scene) continue;
			if (ImGui::MenuItem(entry.Name.c_str(), nullptr, entry.VirtualPath == current))
			{
				m_scenes->Open(entry.VirtualPath);
			}
		}
		ImGui::EndMenu();
	}

	void MainMenuBar::DrawNewSceneModal()
	{
		static constexpr const char* kPopup = "New Scene";
		if (std::exchange(m_openNewScene, false))
		{
			m_newSceneName.clear();
			ImGui::OpenPopup(kPopup);
		}

		ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
		if (!ImGui::BeginPopupModal(kPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;

		if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
		const bool submit = ImGui::InputTextWithHint("##name", "Name", &m_newSceneName, ImGuiInputTextFlags_EnterReturnsTrue);
		ui::TextHint("Content/Scenes/%s.scene.toml", m_newSceneName.c_str());

		ImGui::BeginDisabled(m_newSceneName.empty());
		if (ImGui::Button("Create") || (submit && !m_newSceneName.empty()))
		{
			m_scenes->Create(m_newSceneName);
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndDisabled();

		ImGui::SameLine();
		if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}

	void MainMenuBar::DrawPlayControls()
	{
		const PlayState state = GEngine->GetPlayState();
		const EditorPalette& palette = EditorPalette::Get();

		const f32 width = ImGui::GetFrameHeight() * 3.0f + ImGui::GetStyle().ItemSpacing.x * 2.0f;
		ImGui::SetCursorPosX(ImMax(ImGui::GetCursorPosX(), (ImGui::GetWindowWidth() - width) * 0.5f));

		// Copied: the names share one ImGui buffer
		const std::string playShortcut  = CommandRegistry::ShortcutName(*m_commands->Find("play.toggle"));
		const std::string pauseShortcut = CommandRegistry::ShortcutName(*m_commands->Find("play.pause"));

		if (ui::IconButton(ICON_FA_PLAY, std::format("Play ({})", playShortcut).c_str(), state == PlayState::Playing, palette.Playing))
		{
			if (state == PlayState::Edit)
				m_play->Play();
			else if (state == PlayState::Paused)
				m_play->TogglePause();
		}

		ImGui::BeginDisabled(state == PlayState::Edit);
		if (ui::IconButton(ICON_FA_PAUSE, std::format("Pause ({})", pauseShortcut).c_str(), state == PlayState::Paused, palette.Paused))
		{
			m_play->TogglePause();
		}
		if (ui::IconButton(ICON_FA_STOP, std::format("Stop ({})", playShortcut).c_str()))
		{
			m_play->Stop();
		}
		ImGui::EndDisabled();

		// Amber rule under the menu bar while the game runs
		if (state != PlayState::Edit)
		{
			const ImRect bar = ImGui::GetCurrentWindow()->Rect();
			ImGui::GetForegroundDrawList(ImGui::GetWindowViewport())->AddLine(ImVec2(bar.Min.x, bar.Max.y - 1.0f), ImVec2(bar.Max.x, bar.Max.y - 1.0f),
				ImGui::GetColorU32(state == PlayState::Playing ? palette.Playing : palette.Paused), 2.0f);
		}
	}
}
