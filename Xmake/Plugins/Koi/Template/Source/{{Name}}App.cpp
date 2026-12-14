#include "{{Name}}App.h"
#include "Koi/Engine/Platform/InputManager.h"
#include "Koi/Engine/Runtime/Engine.h"
#include "Koi/Engine/Runtime/Registries.h"

std::unique_ptr<koi::AppBase> koi::AppBase::Create([[maybe_unused]] koi::CommandLine& cmd)
{
	return std::make_unique<{{Name}}App>();
}

void {{Name}}App::OnRegister([[maybe_unused]] koi::Registries& r)
{
	// Register game components, systems and prefabs here (see Projects/Sandbox/Source/Components)
}

void {{Name}}App::OnInit()
{
	// Editor-only code (inspectors, panels) goes in Editor/{{Name}}Editor.cpp
}

void {{Name}}App::OnTick(koi::f32 /*dt*/)
{
	koi::Engine& engine = *GetEngine();
	if (engine.GetSubsystem<koi::InputManager>().IsActionPressed("Quit"))
		engine.QuitGame();
}
