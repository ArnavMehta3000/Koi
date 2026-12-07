#include "Components/CameraController.h"
#include "Koi/Engine/Platform/InputManager.h"
#include "Koi/Engine/Math/Scalar.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include <algorithm>
#include <optional>

namespace ff
{
	void CameraControllerSystem::Each(const koi::SystemContext& ctx, koi::Entity, koi::Transform& transform, CameraController& camera)
	{
		ZoneScoped;
		const koi::InputManager& input = ctx.Input;
		const koi::f32 yawInput   = input.GetAction("CameraYaw");
		const koi::f32 pitchInput = input.GetAction("CameraPitch");

		// The fox is top-level, so its Transform is already its world pose
		std::optional<koi::Vector3> target;
		ctx.World.GetECS().Each<const FoxController, const koi::Transform>([&](const FoxController&, const koi::Transform& fox) { target = fox.Position; });
		if (!target) return;

		// Stick right turns the view right; stick up looks up, which lowers the camera
		camera.Yaw   = *camera.Yaw - yawInput * koi::math::DegToRad(camera.YawSpeed) * ctx.DeltaTime;
		camera.Pitch = std::clamp(*camera.Pitch - pitchInput * koi::math::DegToRad(camera.PitchSpeed) * ctx.DeltaTime,
			koi::math::DegToRad(camera.MinPitch), koi::math::DegToRad(camera.MaxPitch));

		const koi::Vector3 goal = *target + koi::Vector3::Up * camera.TargetHeight;
		camera.Pivot    = *camera.HasPivot ? koi::math::ExpDecay(*camera.Pivot, goal, camera.FollowSharpness, ctx.DeltaTime) : goal;
		camera.HasPivot = true;

		// The camera looks down -Z, so an offset along +Z under the same rotation faces the pivot
		const koi::Quaternion rotation = koi::Quaternion::CreateFromYawPitchRoll(*camera.Yaw, -*camera.Pitch, 0.0f);
		transform.Rotation = rotation;
		transform.Position = *camera.Pivot + koi::Vector3::Transform(koi::Vector3(0.0f, 0.0f, camera.Distance), rotation);
	}
}
