#include "Koi/Engine/ECS/ComponentRegistry.h"
#include "Koi/Engine/ECS/ComponentSerializers.h"
#include "Koi/Engine/ECS/Components.h"
#include "Koi/Engine/Logging/Logger.h"
#include "Koi/Engine/Math/Transform.h"
#include "Koi/Engine/Core/ReflectSerializer.h"
#include <algorithm>

namespace koi
{
	void ComponentRegistry::Register(std::unique_ptr<IComponentType> type)
	{
		if (!type) return;

		if (Find(type->Key()))
		{
			KOI_LOG(ECS, Error, "Component '{}' is already registered; ignoring the second registration", type->Key());
			return;
		}

		KOI_LOG(ECS, Trace, "Registered component '{}' (draw order {})", type->Key(), type->DrawOrder());

		const auto at = std::ranges::upper_bound(m_types, type->DrawOrder(), {},
			[](const std::unique_ptr<IComponentType>& t) { return t->DrawOrder(); });

		m_types.insert(at, std::move(type));
	}

	const IComponentType* ComponentRegistry::Find(std::string_view key) const
	{
		const auto it = std::ranges::find_if(m_types,
			[key](const std::unique_ptr<IComponentType>& t) { return t->Key() == key; });

		return it != m_types.end() ? it->get() : nullptr;
	}

	void ComponentRegistry::RegisterEngineComponents()
	{
		Register<ComponentType<Transform>>(0, true);
		Register<ComponentType<MeshRef>>(10);
		Register<ComponentType<MaterialRef>>(11);
		Register<ComponentType<Animator>>(15);
		Register<ComponentType<CameraComponent>>(20);
		Register<ComponentType<Light>>(30);
		Register<ComponentType<Sky>>(35);
		Register<ComponentType<PostProcess>>(40);
	}
}
