#pragma once
#include "Koi/Editor/Inspectors/ComponentInspector.h"
#include "Koi/Editor/UI/UI.h"
#include "Koi/Engine/Assets/AssetTypes.h"
#include "Koi/Engine/ECS/Prefab.h"
#include "Koi/Engine/Core/ReflectSerializer.h"
#include <imgui.h>
#include <filesystem>
#include <imgui_stdlib.h>
#include <string>

// One ImGui widget per reflected field; components with custom widgets keep their own inspector
namespace koi::editor
{
	namespace utils
	{
		namespace fs = std::filesystem;

		// "PopDuration" -> "Pop Duration"
		inline std::string FieldLabel(std::string_view name)
		{
			std::string out;
			for (size_t i = 0; i < name.size(); ++i)
			{
				if (i > 0 && std::isupper(static_cast<unsigned char>(name[i])))
					out += ' ';

				out += name[i];
			}
			return out;
		}

		template <typename T> inline constexpr bool kIsPrefabRef = false;
		template <typename P> inline constexpr bool kIsPrefabRef<PrefabRef<P>> = true;

		// Takes a dropped .prefab.toml
		template <typename P>
		bool DrawPrefabRef(const char* id, PrefabRef<P>& value)
		{
			const std::string_view path = value.GetPath();
			const std::string file      = fs::path(path).filename().string();
			const std::string name      = file.substr(0, file.size() - koi::utils::AssetExtensionOf(file).size());

			std::string dropped;
			if (!ui::AssetField(id, ui::AssetKindIcon(AssetKind::Prefab), name, path, dropped, true)) return false;

			if (dropped.empty())
			{
				value = {};
				return true;
			}

			if (const AssetTypeInfo* type = koi::utils::FindAssetTypeForFile(dropped); !type || type->Kind != AssetKind::Prefab)
			{
				KOI_LOG(Editor, Warn, "Dropped asset is not a prefab: {}", dropped);
				return false;
			}

			PrefabRef<P> loaded = PrefabRef<P>::Load(dropped);
			if (!loaded) return false;

			value = std::move(loaded);
			return true;
		}

		// One property-grid row per leaf; Transient<> and arrays recurse into rows of their own
		template <typename T>
		bool DrawReflectedField(const char* label, T& value)
		{
			if constexpr (refl::kIsTransient<T>)
			{
				ImGui::BeginDisabled();
				DrawReflectedField(label, value.get());
				ImGui::EndDisabled();
				return false;
			}
			else if constexpr (requires { std::tuple_size<T>::value; })  // std::array
			{
				bool changed = false;
				for (size_t i = 0; i < value.size(); ++i)
				{
					const std::string elem = std::string(label) + "[" + std::to_string(i) + "]";
					changed |= DrawReflectedField(elem.c_str(), value[i]);
				}
				return changed;
			}
			else if constexpr (requires { ui::Property(label, value); })
			{
				return ui::Property(label, value);
			}
			else if constexpr (kIsPrefabRef<T>)
			{
				ui::PropertyLabel(label);
				return DrawPrefabRef((std::string("##") + label).c_str(), value);
			}
			else
			{
				ui::PropertyLabel(label);
				ImGui::TextDisabled("(no widget)");
				return false;
			}
		}

		// Every field as a row of its own property grid, so custom inspectors can call it anywhere
		template <typename T>
		bool DrawReflected(T& value)
		{
			if (!ui::BeginPropertyGrid("##reflected")) return false;

			bool changed = false;
			refl::ForEachField(value, [&](const refl::FieldInfo& field, auto& member)
			{
				changed |= DrawReflectedField(FieldLabel(field.Name).c_str(), member);
			});
			ui::EndPropertyGrid();
			return changed;
		}
	}

	// Drop-in inspector for a component that has no custom widgets
	template <typename T>
	class ReflectedInspector final : public ComponentInspector<T>
	{
	public:
		void Draw(Entity e) override
		{
			if (T* value = e.TryGet<T>()) utils::DrawReflected(*value);
		}
	};
}
