#pragma once
#include "Koi/Editor/Inspectors/ComponentInspector.h"
#include "Koi/Editor/UI/UI.h"
#include "Koi/Engine/Assets/AssetTypes.h"
#include "Koi/Engine/ECS/Prefab.h"
#include "Koi/Engine/Core/ReflectSerializer.h"
#include <imgui.h>
#include <array>
#include <filesystem>
#include <imgui_stdlib.h>
#include <string>
#include <utility>
#include <variant>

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
			const std::string_view path = value.GetAsset().GetPath();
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

		template <typename T>
		bool DrawReflectedFields(T& value);

		// Picks a variant's alternative by its NameOf
		template <typename V>
		bool DrawVariantPicker(const char* label, V& value)
		{
			constexpr size_t kCount = std::variant_size_v<V>;
			std::array<std::string, kCount> names;
			[&]<size_t... I>(std::index_sequence<I...>)
			{
				((names[I] = FieldLabel(refl::NameOf<std::variant_alternative_t<I, V>>())), ...);
			}(std::make_index_sequence<kCount>{});

			std::array<const char*, kCount> items{};
			for (size_t i = 0; i < kCount; ++i)
			{
				items[i] = names[i].c_str();
			}

			i32 index = static_cast<i32>(value.index());
			if (!ui::ComboProperty(label, index, items)) return false;

			const size_t picked = static_cast<size_t>(index);
			if (picked == value.index()) return false;
			[&]<size_t... I>(std::index_sequence<I...>)
			{
				((I == picked ? (value.template emplace<I>(), 0) : 0), ...);
			}(std::make_index_sequence<kCount>{});

			return true;
		}

		// One property-grid row per leaf; Transient<>, arrays, variants and nested structs recurse into rows of their own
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
			else if constexpr (refl::kIsVariant<T>)
			{
				bool changed = DrawVariantPicker(label, value);
				changed |= std::visit([](auto& alternative) { return DrawReflectedField("##alternative", alternative); }, value);
				return changed;
			}
			else if constexpr (refl::Reflected<T>)
			{
				return DrawReflectedFields(value);
			}
			else
			{
				ui::PropertyLabel(label);
				ui::TextHint("(no widget)");
				return false;
			}
		}

		// Rows only, for a grid that is already open
		template <typename T>
		bool DrawReflectedFields(T& value)
		{
			bool changed = false;
			refl::ForEachField(value, [&](const refl::FieldInfo& field, auto& member)
			{
				ImGui::PushID(field.Name.data(), field.Name.data() + field.Name.size());
				changed |= DrawReflectedField(FieldLabel(field.Name).c_str(), member);
				ImGui::PopID();
			});
			return changed;
		}

		// Every field as a row of its own property grid, so custom inspectors can call it anywhere
		template <typename T>
		bool DrawReflected(T& value)
		{
			if (!ui::BeginPropertyGrid("##reflected")) return false;

			const bool changed = DrawReflectedFields(value);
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
