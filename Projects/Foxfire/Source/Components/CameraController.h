#pragma once
#include "Components/FoxController.h"
#include "Koi/Engine/Core/ReflectSerializer.h"
#include "Koi/Engine/ECS/System.h"
#include "Koi/Engine/Math/Transform.h"

namespace ff
{
	// Orbits the camera around the entity with a FoxController
	struct CameraController
	{
		static constexpr std::string_view kKey = "CameraController";

		koi::f32 Distance        = 4.0f;
		koi::f32 TargetHeight    = 0.5f;    // aim this far above the fox's origin
		koi::f32 YawSpeed        = 120.0f;  // degrees per second at full stick
		koi::f32 PitchSpeed      = 90.0f;
		koi::f32 MinPitch        = -10.0f;  // degrees
		koi::f32 MaxPitch        = 60.0f;
		koi::f32 FollowSharpness = 10.0f;   // higher catches up faster

		koi::Transient<koi::f32> Yaw;    // radians
		koi::Transient<koi::f32> Pitch;

		KOI_REFLECT(CameraController, Distance, TargetHeight, YawSpeed, PitchSpeed, MinPitch, MaxPitch, FollowSharpness, Yaw, Pitch);
	};

	class CameraControllerSystem final : public koi::System<koi::Transform, CameraController>
	{
	public:
		using RunsAfter = koi::SystemList<FoxControllerSystem>;

		void Each(const koi::SystemContext& ctx, koi::Entity e, koi::Transform& transform, CameraController& camera) override;
	};
}
