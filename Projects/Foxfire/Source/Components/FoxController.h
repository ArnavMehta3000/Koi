#pragma once
#include "Koi/Engine/Core/ReflectSerializer.h"
#include "Koi/Engine/ECS/Components.h"
#include "Koi/Engine/ECS/System.h"
#include "Koi/Engine/Math/Transform.h"

namespace ff
{
	struct FoxController
	{
		static constexpr std::string_view kKey = "FoxController";

		koi::f32 WalkSpeed    = 2.0f;    // units per second
		koi::f32 SprintSpeed  = 5.0f;
		koi::f32 Acceleration = 10.0f;   // units per second, per second
		koi::f32 TurnSpeed    = 540.0f;  // degrees per second

		koi::Transient<koi::f32> Speed;  // current ground speed

		KOI_REFLECT(FoxController, WalkSpeed, SprintSpeed, Acceleration, TurnSpeed, Speed);
	};

	class FoxControllerSystem final : public koi::System<koi::Transform, FoxController, koi::Animator>
	{
	public:
		void Each(const koi::SystemContext& ctx, koi::Entity e, koi::Transform& transform, FoxController& fox, koi::Animator& animator) override;
	};
}
