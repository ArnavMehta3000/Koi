#include "SurfApp.h"
#include "Components/Obstacle.h"
#include "Components/PlayerMover.h"
#include "Koi/Engine/Platform/InputManager.h"
#include "Koi/Engine/Runtime/Engine.h"
#include "Koi/Engine/Runtime/Registries.h"

std::unique_ptr<koi::AppBase> koi::AppBase::Create([[maybe_unused]] koi::CommandLine& cmd)
{
	return std::make_unique<game::SurfApp>();
}

namespace game
{
	void SurfApp::OnRegister(koi::Registries& r)
	{
		r.Components.Register<koi::ComponentType<PlayerMover>>(50);
		r.Components.Register<koi::ComponentType<Obstacle>>(51);
		r.Components.Register<koi::ComponentType<ObstacleSpawner>>(52);
		r.Prefabs.Register<ObstaclePrefab>();

		r.Systems.Register<PlayerMoverSystem>();
		r.Systems.Register<ObstacleSpawnSystem>();
		r.Systems.Register<ObstacleMoveSystem>();
		r.Observers.Register<ObstacleHitObserver>();

		Modules::Register(r);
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
