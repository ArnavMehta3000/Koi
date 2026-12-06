#include "FoxfireApp.h"
#include "Koi/Engine/Platform/InputManager.h"
#include "Koi/Engine/Runtime/Engine.h"

std::unique_ptr<koi::AppBase> koi::AppBase::Create([[maybe_unused]] koi::CommandLine& cmd)
{
	return std::make_unique<FoxfireApp>();
}

void FoxfireApp::OnRegisterComponents()
{
	// Register game components here (see Projects/Sandbox/Source/Components)
}

void FoxfireApp::OnInit()
{
	// Editor-only code (inspectors, panels) goes in Editor/FoxfireEditor.cpp
}

void FoxfireApp::OnTick(koi::f32 /*dt*/)
{
	koi::Engine& engine = *GetEngine();
	if (engine.GetSubsystem<koi::InputManager>().IsActionPressed("Quit"))
		engine.QuitGame();
}
