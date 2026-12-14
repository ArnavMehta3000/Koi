#pragma once
#include "Koi/Engine/ECS/Components.h"
#include "Koi/Engine/Core/Serializer.h"
#include <concepts>

namespace koi
{
	// `{ id = "..." }`, or `{ path = "..." }` for a generated or hand-named file
	template<typename R> requires std::derived_from<R, AssetRef<typename R::AssetType>>
	struct Serializer<R>
	{
		static toml::table Serialize(const R& ref)
		{
			toml::table table;
			if (const UUID id = ref.GetId(); !id.is_nil())
				table.insert("id", utils::ToString(id));
			else
				table.insert("path", std::string(ref.GetPath()));
			return table;
		}

		static std::optional<R> Deserialize(const toml::node& node)
		{
			const toml::table* table = node.as_table();
			if (!table) return std::nullopt;

			const std::optional<std::string> idOrPath = (*table)["id"].value<std::string>();
			R ref{ R::Load(idOrPath ? *idOrPath : (*table)["path"].value_or(std::string())) };
			return ref ? std::optional<R>(std::move(ref)) : std::nullopt;
		}
	};
}
