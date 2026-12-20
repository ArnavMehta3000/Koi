#pragma once
#include "Koi/Engine/ECS/FactoryRegistry.h"
#include "Koi/Engine/ECS/System.h"

namespace koi
{
	class SystemRegistry : public FactoryRegistry<ISystem> {};
}
