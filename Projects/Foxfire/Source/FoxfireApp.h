#pragma once
#include "Koi/Engine/Runtime/AppBase.h"

namespace ff
{
	class FoxfireApp : public koi::AppBase
	{
	public:
		void OnRegisterComponents(koi::ComponentRegistry& components) override;
		void OnRegisterSystems(koi::SystemRegistry& systems, koi::ObserverRegistry& observers) override;
		void OnTick(koi::f32 dt) override;
	};
}
