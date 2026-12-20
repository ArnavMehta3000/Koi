#pragma once
#include "Koi/Engine/ECS/FactoryRegistry.h"
#include "Koi/Engine/ECS/Observer.h"

namespace koi
{
	// A class rather than an alias so it can be forward declared
	class ObserverRegistry : public FactoryRegistry<IObserver> {};
}
