#pragma once
#include <concepts>
#include <functional>
#include <memory>
#include <vector>

namespace koi
{
	// Types registered once as factories, then instantiated by every World that is created
	template<typename Interface>
	class FactoryRegistry
	{
	public:
		template<std::derived_from<Interface> T, typename... Args>
		void Register(Args&&... args)
		{
			m_factories.push_back([...args = std::forward<Args>(args)]
			{
				auto instance = std::make_unique<T>(args...);
				instance->template SetTraits<T>();
				return std::unique_ptr<Interface>(std::move(instance));
			});
		}

		[[nodiscard]] std::vector<std::unique_ptr<Interface>> Instantiate() const
		{
			std::vector<std::unique_ptr<Interface>> instances;
			instances.reserve(m_factories.size());
			for (const CreateFunc& factory : m_factories)
			{
				instances.push_back(factory());
			}
			return instances;
		}

	private:
		using CreateFunc = std::function<std::unique_ptr<Interface>()>;
		std::vector<CreateFunc> m_factories;
	};
}
