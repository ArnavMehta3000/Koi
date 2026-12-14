#pragma once
#include "Koi/Engine/Runtime/AppBase.h"

namespace ff
{
	class FoxfireApp : public koi::AppBase
	{
	public:
		void OnRegister(koi::Registries& r) override;
		void OnTick(koi::f32 dt) override;
	};
}
