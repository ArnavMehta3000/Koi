#include "Components/CameraController.h"
#include "Koi/Engine/Platform/InputManager.h"
#include <optional>

namespace ff
{
	void CameraControllerSystem::Each(const koi::SystemContext& ctx, koi::Entity, koi::Transform& transform, CameraController& camera)
	{
		const koi::InputManager& input = ctx.Input;
		const koi::f32 yawInput   = input.GetAction("CameraYaw");
		const koi::f32 pitchInput = input.GetAction("CameraPitch");

		// The fox is top-level, so its Transform is already its world pose
		std::optional<koi::Vector3> target;
		ctx.World.GetECS().Each<const FoxController, const koi::Transform>([&](const FoxController&, const koi::Transform& fox) { target = fox.Position; });
		if (!target) return;

		// TODO: gameplay
	}
}
