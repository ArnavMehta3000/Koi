#include "FoxfireApp.h"
#include "Components/CameraController.h"
#include "Components/FoxController.h"
#include "Koi/Engine/Platform/InputManager.h"
#include "Koi/Engine/Runtime/Engine.h"
#include "Koi/Engine/Runtime/Registries.h"

std::unique_ptr<koi::AppBase> koi::AppBase::Create([[maybe_unused]] koi::CommandLine& cmd)
{
	return std::make_unique<ff::FoxfireApp>();
}

namespace ff
{
	void FoxfireApp::OnRegister(koi::Registries& r)
	{
		r.Components.Register<koi::ComponentType<FoxController>>(50);
		r.Components.Register<koi::ComponentType<CameraController>>(51);

		r.Systems.Register<FoxControllerSystem>();
		r.Systems.Register<CameraControllerSystem>();
	}

	void FoxfireApp::OnTick(koi::f32 /*dt*/)
	{
		koi::Engine& engine = *GetEngine();
		if (engine.GetSubsystem<koi::InputManager>().IsActionPressed("Quit"))
		{
			engine.QuitGame();
		}
	}
}
