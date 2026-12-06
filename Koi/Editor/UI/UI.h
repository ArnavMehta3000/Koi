#pragma once
#include "Koi/Engine/Assets/AssetTypes.h"
#include "Koi/Engine/Core/Reflect.h"
#include "Koi/Engine/Core/Types.h"
#include "Koi/Engine/Math/MathTypes.h"
#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace koi::editor::ui
{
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

	void TextHint(const char* fmt, ...) IM_FMTARGS(1);
	void TextWarning(const char* fmt, ...) IM_FMTARGS(1);
	void TextError(const char* fmt, ...) IM_FMTARGS(1);

	// Centered in the space left in the window; '\n' splits lines
	void EmptyState(const char* icon, const char* fmt, ...) IM_FMTARGS(2);

	enum class RenameResult { None, Commit, Cancel };

	// Fills the row and takes keyboard focus while focus is set. Commit never leaves buffer empty
	RenameResult InlineRename(const char* id, std::string& buffer, bool& focus);

	// Drag-drop on the last item. Payloads are copied bytes; AcceptPayload goes inside Begin/EndDragDropTarget
	template <typename T> requires std::is_trivially_copyable_v<T>
	void DragSource(const char* type, const T& value, const char* preview)
	{
		if (!ImGui::BeginDragDropSource()) return;
		ImGui::SetDragDropPayload(type, &value, sizeof(T));
		ImGui::TextUnformatted(preview);
		ImGui::EndDragDropSource();
	}

	template <typename T> requires std::is_trivially_copyable_v<T>
	[[nodiscard]] const T* AcceptPayload(const char* type, ImGuiDragDropFlags flags = 0)
	{
		const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(type, flags);
		if (!payload) return nullptr;
		IM_ASSERT(payload->DataSize == sizeof(T));
		return static_cast<const T*>(payload->Data);
	}

	// Asset drags carry the virtual path
	void AssetDragSource(const std::string& path, const char* preview);
	[[nodiscard]] std::optional<std::string> AcceptAssetDrop();

	// PropertyLabel, then one "##" widget that fills the value column
	bool BeginPropertyGrid(const char* id);
	void EndPropertyGrid();
	void PropertyLabel(const char* label, const char* tooltip = nullptr);

	// Zero Speed and null Format keep the widget's defaults; Max <= Min leaves it unclamped
	struct PropertyOptions
	{
		f32         Speed   = 0.0f;
		f32         Min     = 0.0f;
		f32         Max     = 0.0f;
		const char* Format  = nullptr;
		const char* Tooltip = nullptr;
	};

	// Each draws a whole property grid row
	bool Property(const char* label, bool& value, const PropertyOptions& options = {});
	bool Property(const char* label, f32& value, const PropertyOptions& options = {});
	bool Property(const char* label, i32& value, const PropertyOptions& options = {});
	bool Property(const char* label, u64& value, const PropertyOptions& options = {});
	bool Property(const char* label, std::string& value, const PropertyOptions& options = {});
	bool Property(const char* label, Vector3& value, const PropertyOptions& options = {});
	bool ColorProperty(const char* label, Vector3& value, const PropertyOptions& options = {});
	bool ColorProperty(const char* label, Vector4& value, const PropertyOptions& options = {});
	bool ComboProperty(const char* label, i32& index, std::span<const char* const> items, const PropertyOptions& options = {});
	void ReadOnlyProperty(const char* label, const char* fmt, ...) IM_FMTARGS(2);

	template <typename E> requires std::is_enum_v<E>
	bool Property(const char* label, E& value, const PropertyOptions& options = {})
	{
		static constexpr auto kNames = []
		{
			constexpr auto entries = refl::EnumEntries<E>();
			std::array<const char*, entries.size()> names{};
			for (size_t i = 0; i < entries.size(); ++i)
			{
				names[i] = entries[i].Name.data();
			}
			return names;
		}();

		constexpr auto entries = refl::EnumEntries<E>();
		i32 index = 0;
		for (size_t i = 0; i < entries.size(); ++i)
		{
			if (entries[i].Value == value) index = static_cast<i32>(i);
		}

		if (!ComboProperty(label, index, kNames, options)) return false;
		value = entries[static_cast<size_t>(index)].Value;
		return true;
	}

	bool SectionHeader(const char* label, bool hasMenu = false);
	bool BeginSectionMenu();

	// On change, dropped holds the new virtual path, or is empty when cleared
	bool AssetField(const char* id, const char* icon, std::string_view name, std::string_view path, std::string& dropped, bool clearable = false);
}
