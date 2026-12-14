#include "SurfApp.h"
#include "Components/Obstacle.h"
#include "Components/PlayerMover.h"
#include "Koi/Engine/Runtime/Engine.h"
#include "Koi/Engine/ECS/ComponentRegistry.h"
#include "Koi/Engine/ECS/ObserverRegistry.h"
#include "Koi/Engine/ECS/PrefabRegistry.h"
#include "Koi/Engine/ECS/SystemRegistry.h"
#include "Koi/Engine/Platform/InputManager.h"

std::unique_ptr<koi::AppBase> koi::AppBase::Create([[maybe_unused]] koi::CommandLine& cmd)
{
	return std::make_unique<game::SurfApp>();
}

namespace game
{
	void SurfApp::OnRegisterComponents(koi::ComponentRegistry& components)
	{
		components.Register<koi::ComponentType<PlayerMover>>(50);
		components.Register<koi::ComponentType<Obstacle>>(51);
		components.Register<koi::ComponentType<ObstacleSpawner>>(52);

		GetEngine()->GetRegistry<koi::PrefabRegistry>().Register<ObstaclePrefab>();
	}

	void SurfApp::OnRegisterSystems(koi::SystemRegistry& systems, koi::ObserverRegistry& observers)
	{
		systems.Register<PlayerMoverSystem>();
		systems.Register<ObstacleSpawnSystem>();
		systems.Register<ObstacleMoveSystem>();

		observers.Register<ObstacleHitObserver>();
	}

	void SurfApp::OnTick([[maybe_unused]] koi::f32 dt)
	{
		koi::Engine& engine = *GetEngine();
		if (engine.GetSubsystem<koi::InputManager>().IsActionPressed("Quit"))
		{
			engine.QuitGame();
		}
	}
}
