#pragma once
#include "Koi/Engine/Runtime/AppBase.h"
#include "Koi/Engine/Runtime/Module.h"
#include "Koi/Modules/Physics/Source/PhysicsModule.h"

namespace game
{
	class SurfApp : public koi::AppBase
	{
	public:
		using Modules = koi::ModuleList<koi::PhysicsModule>;

		void OnRegister(koi::Registries& r) override;
		void OnTick(koi::f32 dt) override;
	};
}
