#include "FoxfireApp.h"
#include "Components/CameraController.h"
#include "Components/FoxController.h"
#include "Koi/Engine/ECS/ComponentRegistry.h"
#include "Koi/Engine/ECS/SystemRegistry.h"
#include "Koi/Engine/Platform/InputManager.h"
#include "Koi/Engine/Runtime/Engine.h"

std::unique_ptr<koi::AppBase> koi::AppBase::Create([[maybe_unused]] koi::CommandLine& cmd)
{
	return std::make_unique<ff::FoxfireApp>();
}

namespace ff
{
	void FoxfireApp::OnRegisterComponents(koi::ComponentRegistry& components)
	{
		components.Register<koi::ComponentType<FoxController>>(50);
		components.Register<koi::ComponentType<CameraController>>(51);
	}

	void FoxfireApp::OnRegisterSystems(koi::SystemRegistry& systems, [[maybe_unused]] koi::ObserverRegistry& observers)
	{
		systems.Register<FoxControllerSystem>();
		systems.Register<CameraControllerSystem>();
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
