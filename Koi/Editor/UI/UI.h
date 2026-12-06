#pragma once
#include "Koi/Engine/Assets/AssetTypes.h"
#include "Koi/Engine/Core/Types.h"
#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <span>
#include <string>
#include <string_view>

namespace koi::editor::ui
{
	inline constexpr const char* kAssetDragDropType = "KOI_ASSET";

	void SetHeadingFont(ImFont* font);
	void PushHeadingFont();
	void PopHeadingFont();

	bool DragAxes(const char* label, f32* values, i32 count, f32 speed = 0.05f, const char* format = "%.3f");

	bool IconButton(const char* icon, const char* tooltip, bool active = false, ImVec4 activeColor = ImVec4(0, 0, 0, 0));

	struct Segment
	{
		const char* Icon;
		const char* Tooltip;
	};

	bool SegmentedControl(const char* id, i32& selected, std::span<const Segment> segments);

	[[nodiscard]] const char* AssetKindIcon(AssetKind kind);

	bool SearchBar(const char* id, std::string& text, const char* hint = "Search...");

	// PropertyLabel, then one "##" widget that fills the value column
	bool BeginPropertyGrid(const char* id);
	void EndPropertyGrid();
	void PropertyLabel(const char* label, const char* tooltip = nullptr);

	bool SectionHeader(const char* label, bool hasMenu = false);
	bool BeginSectionMenu();

	// On change, dropped holds the new virtual path, or is empty when cleared
	bool AssetField(const char* id, const char* icon, std::string_view name, std::string_view path, std::string& dropped, bool clearable = false);
}
