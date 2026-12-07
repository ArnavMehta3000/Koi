#pragma once
#include "Koi/Engine/Resources/AnimationAsset.h"
#include <unordered_map>
#include <vector>

namespace koi
{
	class AssetRegistry;
	class ECS;
	class GfxDevice;
	struct Animator;
	struct AnimatorBlend1D;
	struct AnimatorClip;

	// Holds the clips and skeletons the world's Animators name, and poses them every frame
	class AnimationPlayer : public NonCopyable
	{
	public:
		AnimationPlayer(AssetRegistry& assets, GfxDevice& device) : m_assets(&assets), m_device(&device) {}
		~AnimationPlayer();

		// advance is false in Edit, where only scrubbing moves an Animator's time
		void Update(ECS& ecs, f32 dt, bool advance);

		// The skeleton what the Animator plays is for, once loaded
		[[nodiscard]] const Skeleton* FindSkeleton(const Animator& animator) const;

	private:
		struct Loaded
		{
			AnimationHandle Clip;
			SkeletonHandle  Skeleton;
			bool            Used = false;
		};

		Loaded& Resolve(const UUID& clip);
		const Skeleton* Load(const UUID& clip, const AnimationClip*& outClip);

		// Each leaves the pose in m_locals and returns the skeleton it is for, or null when nothing can play
		const Skeleton* PoseClip(Animator& animator, const AnimatorClip& source, f32 dt, bool advance);
		const Skeleton* PoseBlend(Animator& animator, const AnimatorBlend1D& source, f32 dt, bool advance);
		void ApplyFade(Animator& animator, f32 dt);

	private:
		AssetRegistry*                   m_assets = nullptr;
		GfxDevice*                       m_device = nullptr;
		std::unordered_map<UUID, Loaded> m_loaded;
		std::vector<JointPose>           m_locals;
		std::vector<JointPose>           m_blendScratch;
	};
}
