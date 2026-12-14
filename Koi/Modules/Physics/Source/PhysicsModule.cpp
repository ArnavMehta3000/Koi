#include "Koi/Modules/Physics/Source/PhysicsModule.h"
#include "Koi/Modules/Physics/Source/PhysicsComponents.h"
#include "Koi/Modules/Physics/Source/PhysicsDebugDraw.h"
#include "Koi/Modules/Physics/Source/PhysicsSystem.h"
#include "Koi/Engine/Core/Config.h"
#include "Koi/Engine/Core/ReflectSerializer.h"
#include "Koi/Engine/Runtime/Registries.h"

namespace koi
{
	void PhysicsModule::Register(Registries& r)
	{
		r.Components.Register<ComponentType<PhysicsSettings>>(45);
		r.Components.Register<ComponentType<RigidBody>>(46);
		r.Components.Register<ComponentType<Collider>>(47);

		r.Systems.Register<PhysicsSystem>();
#if KOI_DEBUG_DRAW
		r.Systems.Register<PhysicsDebugDrawSystem>();
#endif
	}
}
