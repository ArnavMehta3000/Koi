#include "Koi/Engine/ECS/Prefab.h"
#include <algorithm>

namespace koi
{
	void PrefabRegistry::Register(std::string_view className, Factory factory)
	{
		if (Contains(className))
		{
			KOI_LOG(ECS, Error, "Prefab class '{}' is already registered; ignoring the second registration", className);
			return;
		}

		m_factories.emplace_back(std::string(className), factory);
		KOI_LOG(ECS, Trace, "Registered prefab class '{}'", className);
	}

	bool PrefabRegistry::Contains(std::string_view className) const
	{
		return std::ranges::contains(m_factories, className, [](const auto& entry) { return std::string_view(entry.first); });
	}

	std::unique_ptr<IPrefabTemplate> PrefabRegistry::Create(std::string_view className) const
	{
		const auto it = std::ranges::find(m_factories, className, [](const auto& entry) { return std::string_view(entry.first); });
		return it != m_factories.end() ? it->second() : nullptr;
	}

	void internal::WarnUndeclaredComponents(const toml::table& file, std::string_view path, std::span<const std::string_view> declared)
	{
		for (const auto& [key, value] : file)
		{
			if (value.is_table() && !std::ranges::contains(declared, key.str()))
			{
				KOI_LOG(Assets, Warn, "Prefab {} has a '{}' table its class doesn't declare; it's ignored", path, key.str());
			}
		}
	}
}
