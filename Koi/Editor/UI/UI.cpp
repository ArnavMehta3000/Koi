#include "Koi/Editor/UI/UI.h"
#include "Koi/Editor/ImGui/EditorPalette.h"
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <cstdarg>
#include <cstring>

namespace koi::editor::ui
{
	namespace
	{
		constexpr const char* kAssetDragDropType = "KOI_ASSET";

		ImFont* s_headingFont = nullptr;

		f32         SpeedOr(const PropertyOptions& options, f32 fallback)          { return options.Speed > 0.0f ? options.Speed : fallback; }
		const char* FormatOr(const PropertyOptions& options, const char* fallback) { return options.Format ? options.Format : fallback; }

		template <typename Fn>
		bool Row(const char* label, const PropertyOptions& options, Fn&& widget)
		{
			PropertyLabel(label, options.Tooltip);
			ImGui::PushID(label);
			const bool changed = widget();
			ImGui::PopID();
			return changed;
		}
	}

	void SetHeadingFont(ImFont* font) { s_headingFont = font; }
	void PushHeadingFont()            { ImGui::PushFont(s_headingFont, 0.0f); }
	void PopHeadingFont()             { ImGui::PopFont(); }

	bool DragAxes(const char* label, f32* values, i32 count, f32 speed, const char* format)
	{
		const EditorPalette& palette = EditorPalette::Get();
		const ImVec4 axisColors[4] = { palette.AxisX, palette.AxisY, palette.AxisZ, palette.TextSecondary };

		bool changed = false;
		ImGui::BeginGroup();
		ImGui::PushID(label);
		ImGui::PushMultiItemsWidths(count, ImGui::CalcItemWidth());
		for (i32 i = 0; i < count; ++i)
		{
			if (i > 0)
			{
				ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
			}
			ImGui::PushID(i);
			ImGui::SetNextItemColorMarker(ImGui::ColorConvertFloat4ToU32(axisColors[i % 4]));
			changed |= ImGui::DragFloat("", &values[i], speed, 0.0f, 0.0f, format);
			ImGui::PopID();
			ImGui::PopItemWidth();
		}
		ImGui::PopID();

		if (const char* labelEnd = ImGui::FindRenderedTextEnd(label); labelEnd != label)
		{
			ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
			ImGui::TextUnformatted(label, labelEnd);
		}
		ImGui::EndGroup();
		return changed;
	}

	bool IconButton(const char* icon, const char* tooltip, bool active, ImVec4 activeColor)
	{
		const ImGuiStyle& style = ImGui::GetStyle();
		const bool tinted = activeColor.w > 0.0f;

		ImVec4 background = ImVec4(0, 0, 0, 0);
		ImVec4 text       = style.Colors[ImGuiCol_Text];
		if (active)
		{
			background = tinted ? ImVec4(activeColor.x, activeColor.y, activeColor.z, 0.18f) : style.Colors[ImGuiCol_CheckboxSelectedBg];
			text       = tinted ? activeColor : style.Colors[ImGuiCol_CheckMark];
		}

		ImGui::PushStyleColor(ImGuiCol_Button, background);
		ImGui::PushStyleColor(ImGuiCol_Text, text);
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
		const f32 size = ImGui::GetFrameHeight();
		const bool pressed = ImGui::Button(icon, ImVec2(size, size));
		ImGui::PopStyleVar();
		ImGui::PopStyleColor(2);

		if (tooltip)
		{
			ImGui::SetItemTooltip("%s", tooltip);
		}
		return pressed;
	}

	bool SegmentedControl(const char* id, i32& selected, std::span<const Segment> segments)
	{
		const ImGuiStyle& style = ImGui::GetStyle();
		const f32 size = ImGui::GetFrameHeight();
		const ImVec2 min = ImGui::GetCursorScreenPos();
		const ImVec2 max(min.x + size * static_cast<f32>(segments.size()), min.y + size);

		ImDrawList* drawList = ImGui::GetWindowDrawList();
		drawList->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);

		bool changed = false;
		ImGui::PushID(id);
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, style.ItemSpacing.y));
		for (size_t i = 0; i < segments.size(); ++i)
		{
			if (i > 0)
			{
				ImGui::SameLine();
			}
			ImGui::PushID(static_cast<i32>(i));
			if (IconButton(segments[i].Icon, segments[i].Tooltip, static_cast<i32>(i) == selected) && static_cast<i32>(i) != selected)
			{
				selected = static_cast<i32>(i);
				changed  = true;
			}
			ImGui::PopID();
		}
		ImGui::PopStyleVar();
		ImGui::PopID();

		if (style.FrameBorderSize > 0.0f)
		{
			drawList->AddRect(min, max, ImGui::GetColorU32(ImGuiCol_Border), style.FrameRounding, style.FrameBorderSize);
		}
		return changed;
	}

	const char* AssetKindIcon(AssetKind kind)
	{
		switch (kind)
		{
			case AssetKind::Mesh:      return ICON_FA_SHAPES;
			case AssetKind::Texture:   return ICON_FA_IMAGE;
			case AssetKind::Shader:    return ICON_FA_CODE;
			case AssetKind::Scene:     return ICON_FA_MAP;
			case AssetKind::Material:  return ICON_FA_PALETTE;
			case AssetKind::Prefab:    return ICON_FA_CUBES;
			case AssetKind::Skeleton:  return ICON_FA_BONE;
			case AssetKind::Animation: return ICON_FA_PERSON_RUNNING;
			default:                   return ICON_FA_FILE;
		}
	}

	bool SearchBar(const char* id, std::string& text, const char* hint)
	{
		const ImGuiStyle& style = ImGui::GetStyle();
		const f32 width = ImGui::CalcItemWidth();
		const ImVec2 pos = ImGui::GetCursorScreenPos();
		const f32 iconWidth = ImGui::GetFontSize() + style.ItemInnerSpacing.x;

		ImGui::PushID(id);
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(style.FramePadding.x + iconWidth, style.FramePadding.y));
		ImGui::SetNextItemWidth(width);
		ImGui::SetNextItemAllowOverlap();
		bool changed = ImGui::InputTextWithHint("##text", hint, &text);
		ImGui::PopStyleVar();

		ImGui::GetWindowDrawList()->AddText(ImVec2(pos.x + style.FramePadding.x, pos.y + style.FramePadding.y),
			ImGui::GetColorU32(ImGuiCol_TextDisabled), ICON_FA_MAGNIFYING_GLASS);

		if (!text.empty())
		{
			ImGui::SameLine(0.0f, 0.0f);
			ImGui::SetCursorScreenPos(ImVec2(pos.x + width - ImGui::GetFrameHeight(), pos.y));
			if (IconButton(ICON_FA_XMARK, "Clear"))
			{
				text.clear();
				changed = true;
			}
		}
		ImGui::PopID();
		return changed;
	}

	void TextHint(const char* fmt, ...)
	{
		va_list args;
		va_start(args, fmt);
		ImGui::TextDisabledV(fmt, args);
		va_end(args);
	}

	void TextWarning(const char* fmt, ...)
	{
		va_list args;
		va_start(args, fmt);
		ImGui::TextColoredV(EditorPalette::Get().Warning, fmt, args);
		va_end(args);
	}

	void TextError(const char* fmt, ...)
	{
		va_list args;
		va_start(args, fmt);
		ImGui::TextColoredV(EditorPalette::Get().Error, fmt, args);
		va_end(args);
	}

	void EmptyState(const char* icon, const char* fmt, ...)
	{
		const char* text;
		const char* textEnd;
		va_list args;
		va_start(args, fmt);
		ImFormatStringToTempBufferV(&text, &textEnd, fmt, args);
		va_end(args);

		const ImGuiStyle& style = ImGui::GetStyle();
		const ImVec2 start      = ImGui::GetCursorPos();
		const ImVec2 avail      = ImGui::GetContentRegionAvail();

		ImGui::PushFont(nullptr, ImGui::GetFontSize() * 2.0f);
		const ImVec2 iconSize = ImGui::CalcTextSize(icon);
		ImGui::PopFont();
		const ImVec2 textSize = ImGui::CalcTextSize(text, textEnd);
		const f32 height = iconSize.y + style.ItemSpacing.y + textSize.y;

		ImGui::SetCursorPos(ImVec2(start.x + ImMax((avail.x - iconSize.x) * 0.5f, 0.0f), start.y + ImMax((avail.y - height) * 0.5f, 0.0f)));
		ImGui::PushFont(nullptr, ImGui::GetFontSize() * 2.0f);
		ImGui::TextDisabled("%s", icon);
		ImGui::PopFont();

		for (const char* line = text; line < textEnd;)
		{
			const char* lineEnd = static_cast<const char*>(std::memchr(line, '\n', textEnd - line));
			if (!lineEnd) lineEnd = textEnd;

			const f32 width = ImGui::CalcTextSize(line, lineEnd).x;
			ImGui::SetCursorPosX(start.x + ImMax((avail.x - width) * 0.5f, 0.0f));
			ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
			ImGui::TextUnformatted(line, lineEnd);
			ImGui::PopStyleColor();
			line = lineEnd + 1;
		}
	}

	RenameResult InlineRename(const char* id, std::string& buffer, bool& focus)
	{
		if (focus)
		{
			ImGui::SetKeyboardFocusHere();
			focus = false;
		}

		ImGui::SetNextItemWidth(-FLT_MIN);
		const bool entered = ImGui::InputText(id, &buffer, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);

		if (ImGui::IsKeyPressed(ImGuiKey_Escape)) return RenameResult::Cancel;
		if (entered || ImGui::IsItemDeactivatedAfterEdit()) return buffer.empty() ? RenameResult::Cancel : RenameResult::Commit;
		if (ImGui::IsItemDeactivated()) return RenameResult::Cancel;
		return RenameResult::None;
	}

	void AssetDragSource(const std::string& path, const char* preview)
	{
		if (!ImGui::BeginDragDropSource()) return;
		ImGui::SetDragDropPayload(kAssetDragDropType, path.c_str(), path.size() + 1);
		ImGui::TextUnformatted(preview);
		ImGui::EndDragDropSource();
	}

	std::optional<std::string> AcceptAssetDrop()
	{
		if (!ImGui::BeginDragDropTarget()) return std::nullopt;

		std::optional<std::string> path;
		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kAssetDragDropType))
		{
			path = static_cast<const char*>(payload->Data);
		}
		ImGui::EndDragDropTarget();
		return path;
	}

	bool BeginPropertyGrid(const char* id)
	{
		constexpr ImGuiTableFlags kFlags = ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings;
		if (!ImGui::BeginTable(id, 2, kFlags)) return false;

		ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthStretch, 0.4f);
		ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.6f);
		return true;
	}

	void EndPropertyGrid() { ImGui::EndTable(); }

	void PropertyLabel(const char* label, const char* tooltip)
	{
		IM_ASSERT(ImGui::GetCurrentTable() && "PropertyLabel must sit between BeginPropertyGrid and EndPropertyGrid");
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(label);
		if (tooltip)
		{
			ImGui::SetItemTooltip("%s", tooltip);
		}

		ImGui::TableNextColumn();
		ImGui::SetNextItemWidth(-FLT_MIN);
	}

	bool Property(const char* label, bool& value, const PropertyOptions& options)
	{
		return Row(label, options, [&] { return ImGui::Checkbox("##value", &value); });
	}

	bool Property(const char* label, f32& value, const PropertyOptions& options)
	{
		return Row(label, options, [&]
		{
			return ImGui::DragFloat("##value", &value, SpeedOr(options, 0.01f), options.Min, options.Max, FormatOr(options, "%.3f"));
		});
	}

	bool Property(const char* label, i32& value, const PropertyOptions& options)
	{
		return Row(label, options, [&]
		{
			return ImGui::DragInt("##value", &value, SpeedOr(options, 1.0f), static_cast<i32>(options.Min), static_cast<i32>(options.Max), FormatOr(options, "%d"));
		});
	}

	bool Property(const char* label, u64& value, const PropertyOptions& options)
	{
		return Row(label, options, [&] { return ImGui::InputScalar("##value", ImGuiDataType_U64, &value, nullptr, nullptr, options.Format); });
	}

	bool Property(const char* label, std::string& value, const PropertyOptions& options)
	{
		return Row(label, options, [&] { return ImGui::InputText("##value", &value); });
	}

	bool Property(const char* label, Vector3& value, const PropertyOptions& options)
	{
		return Row(label, options, [&] { return DragAxes("##value", &value.x, 3, SpeedOr(options, 0.05f), FormatOr(options, "%.3f")); });
	}

	bool ColorProperty(const char* label, Vector3& value, const PropertyOptions& options)
	{
		return Row(label, options, [&] { return ImGui::ColorEdit3("##value", &value.x); });
	}

	bool ColorProperty(const char* label, Vector4& value, const PropertyOptions& options)
	{
		return Row(label, options, [&] { return ImGui::ColorEdit4("##value", &value.x); });
	}

	bool ComboProperty(const char* label, i32& index, std::span<const char* const> items, const PropertyOptions& options)
	{
		return Row(label, options, [&] { return ImGui::Combo("##value", &index, items.data(), static_cast<i32>(items.size())); });
	}

	void ReadOnlyProperty(const char* label, const char* fmt, ...)
	{
		PropertyLabel(label);
		va_list args;
		va_start(args, fmt);
		ImGui::TextDisabledV(fmt, args);
		va_end(args);
	}

	bool SectionHeader(const char* label, bool hasMenu)
	{
		const ImGuiStyle& style = ImGui::GetStyle();
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(style.FramePadding.x, style.FramePadding.y + 1.0f));

		PushHeadingFont();
		const bool open = ImGui::CollapsingHeader(label, ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap);
		PopHeadingFont();
		if (hasMenu)
		{
			ImGui::OpenPopupOnItemClick("##SectionMenu", ImGuiPopupFlags_MouseButtonRight);

			const ImVec2 min = ImGui::GetItemRectMin();
			const ImVec2 max = ImGui::GetItemRectMax();
			ImGui::SameLine();
			ImGui::SetCursorScreenPos(ImVec2(max.x - ImGui::GetFrameHeight(), min.y));
			if (IconButton(ICON_FA_ELLIPSIS_VERTICAL, "More"))
			{
				ImGui::OpenPopup("##SectionMenu");
			}
		}

		ImGui::PopStyleVar();
		return open;
	}

	bool BeginSectionMenu() { return ImGui::BeginPopup("##SectionMenu"); }

	bool AssetField(const char* id, const char* icon, std::string_view name, std::string_view path, std::string& dropped, bool clearable)
	{
		const ImGuiStyle& style = ImGui::GetStyle();
		const f32 clearWidth = clearable ? ImGui::GetFrameHeight() + style.ItemInnerSpacing.x : 0.0f;
		const std::string label = std::string(icon) + "  " + (name.empty() ? std::string("None") : std::string(name)) + "##" + id;

		bool changed = false;
		ImGui::PushID(id);
		ImGui::PushStyleColor(ImGuiCol_Button, style.Colors[ImGuiCol_FrameBg]);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, style.Colors[ImGuiCol_FrameBgHovered]);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, style.Colors[ImGuiCol_FrameBgActive]);
		if (name.empty())
		{
			ImGui::PushStyleColor(ImGuiCol_Text, style.Colors[ImGuiCol_TextDisabled]);
		}
		ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));
		ImGui::Button(label.c_str(), ImVec2(ImMax(ImGui::GetContentRegionAvail().x - clearWidth, 1.0f), 0.0f));
		ImGui::PopStyleVar();
		ImGui::PopStyleColor(name.empty() ? 4 : 3);
		ImGui::SetItemTooltip("%s", path.empty() ? "Drag an asset here from the Assets panel" : std::string(path).c_str());

		if (auto asset = AcceptAssetDrop())
		{
			dropped = std::move(*asset);
			changed = true;
		}

		if (clearable)
		{
			ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
			ImGui::BeginDisabled(name.empty());
			if (IconButton(ICON_FA_XMARK, "Clear"))
			{
				dropped.clear();
				changed = true;
			}
			ImGui::EndDisabled();
		}
		ImGui::PopID();
		return changed;
	}
}
