#pragma once
#include "Koi/Engine/ECS/ComponentRegistry.h"
#include "Koi/Engine/ECS/ObserverRegistry.h"
#include "Koi/Engine/ECS/PrefabRegistry.h"
#include "Koi/Engine/ECS/SystemRegistry.h"

namespace koi
{
	struct Registries
	{
		ComponentRegistry& Components;
		SystemRegistry&    Systems;
		ObserverRegistry&  Observers;
		PrefabRegistry&    Prefabs;
	};
}
