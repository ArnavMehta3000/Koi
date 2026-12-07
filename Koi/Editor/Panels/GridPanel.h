#pragma once
#include "Koi/Editor/Core/Panel.h"
#include <IconsFontAwesome6.h>

namespace koi::editor
{
	class EditorContext;
	class Grid;
	class UndoStack;

	// Settings for the ground grid, the same ones the Gizmos menu toggles
	class GridPanel : public Panel
	{
	public:
		static constexpr PanelInfo kInfo{ .Name = "Grid", .Icon = ICON_FA_BORDER_ALL };

		explicit GridPanel(EditorContext* ctx);

		void OnDraw() override;

		void SaveState(toml::table& state) const override;
		void LoadState(const toml::table& state) override;

	private:
		Grid*      m_grid = nullptr;
		UndoStack* m_undo = nullptr;
	};
}
