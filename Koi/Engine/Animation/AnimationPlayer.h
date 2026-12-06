#pragma once
#include "Koi/Engine/Resources/AnimationAsset.h"
#include <unordered_map>
#include <vector>

namespace koi
{
	class ECS;

	// Holds the clips and skeletons the world's Animators name, and poses them every frame
	class AnimationPlayer : public NonCopyable
	{
	public:
		~AnimationPlayer();

		// advance is false in Edit, where only scrubbing moves an Animator's time
		void Update(ECS& ecs, f32 dt, bool advance);

		[[nodiscard]] const Skeleton* FindSkeleton(const UUID& clip) const;

	private:
		struct Loaded
		{
			AnimationHandle Clip;
			SkeletonHandle  Skeleton;
			bool            Used = false;
		};

		Loaded& Resolve(const UUID& clip);

	private:
		std::unordered_map<UUID, Loaded> m_loaded;
		std::vector<JointPose>           m_locals;
	};
}
