#include "Components/FoxController.h"
#include "Components/CameraController.h"
#include "Koi/Engine/Platform/InputManager.h"
#include "Koi/Engine/Math/Scalar.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include <algorithm>
#include <cmath>

namespace ff
{
	void FoxControllerSystem::Each(const koi::SystemContext& ctx, koi::Entity, koi::Transform& transform, FoxController& fox, koi::Animator& animator)
	{
		ZoneScoped;
		const koi::InputManager& input = ctx.Input;
		const koi::Vector2 move(input.GetAction("MoveX"), input.GetAction("MoveY"));
		const bool sprint = input.IsActionDown("Sprint");

		koi::f32 cameraYaw = 0.0f;
		ctx.World.GetECS().Each<const CameraController>([&](const CameraController& camera) { cameraYaw = *camera.Yaw; });

		// W is -Z; turn the stick into a world direction relative to the camera
		koi::Vector3 wish = koi::Vector3::Transform(koi::Vector3(move.x, 0.0f, -move.y), koi::Quaternion::CreateFromAxisAngle(koi::Vector3::Up, cameraYaw));
		const koi::f32 amount = std::min(wish.Length(), 1.0f);

		const koi::f32 targetSpeed = amount * (sprint ? fox.SprintSpeed : fox.WalkSpeed);
		fox.Speed = koi::math::MoveTowards(*fox.Speed, targetSpeed, fox.Acceleration * ctx.DeltaTime);

		// The Fox model faces +Z; turn toward the wish direction at a capped rate, then run along the facing
		const koi::Vector3 facing = koi::Vector3::Transform(koi::Vector3::UnitZ, transform.Rotation);
		koi::f32 yaw = std::atan2(facing.x, facing.z);
		if (amount > 1e-3f)
		{
			const koi::f32 delta   = koi::math::Wrap(std::atan2(wish.x, wish.z) - yaw, -koi::kPi, koi::kPi);
			const koi::f32 maxTurn = koi::math::DegToRad(fox.TurnSpeed) * ctx.DeltaTime;
			yaw += std::clamp(delta, -maxTurn, maxTurn);
			transform.Rotation = koi::Quaternion::CreateFromAxisAngle(koi::Vector3::Up, yaw);
		}

		transform.Position += koi::Vector3(std::sin(yaw), 0.0f, std::cos(yaw)) * *fox.Speed * ctx.DeltaTime;

		if (koi::AnimatorBlend1D* blend = animator.GetIf<koi::AnimatorBlend1D>())
		{
			// Set anim speed: 0.5 on walk, 1 otherwise
			animator.Speed = *fox.Speed < fox.WalkSpeed
				? 1.0f : *fox.Speed >= fox.WalkSpeed && *fox.Speed < fox.SprintSpeed
				? 0.5f : 1.0f;

			// Survey at rest, Walk at WalkSpeed, Run at SprintSpeed
			blend->Parameter = *fox.Speed <= fox.WalkSpeed
				? koi::math::RemapClamped(*fox.Speed, 0.0f, fox.WalkSpeed, 0.0f, 0.5f)
				: koi::math::RemapClamped(*fox.Speed, fox.WalkSpeed, fox.SprintSpeed, 0.5f, 1.0f);
		}
	}
}
