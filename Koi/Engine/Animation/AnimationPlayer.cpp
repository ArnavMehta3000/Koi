#include "Koi/Engine/Animation/AnimationPlayer.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/ECS/Components.h"
#include "Koi/Engine/ECS/Core/ECS.h"
#include "Koi/Engine/Graphics/Renderer.h"
#include "Koi/Engine/Logging/Logger.h"
#include "Koi/Engine/Resources/AssetRegistry.h"
#include "Koi/Engine/Runtime/Engine.h"
#include <algorithm>
#include <cmath>

namespace koi
{
	namespace
	{
		void Release(AssetRegistry& assets, GfxDevice& device, AnimationHandle clip, SkeletonHandle skeleton)
		{
			if (clip)     assets.Cache<AnimationClip>().Release(device, clip);
			if (skeleton) assets.Cache<Skeleton>().Release(device, skeleton);
		}
	}

	AnimationPlayer::~AnimationPlayer()
	{
		Engine& engine = Engine::Get();
		auto& registry = engine.GetSubsystem<AssetRegistry>();
		auto& device   = engine.GetSubsystem<Renderer>().GetDevice();

		for (const auto& [id, loaded] : m_loaded)
		{
			Release(registry, device, loaded.Clip, loaded.Skeleton);
		}
	}

	void AnimationPlayer::Update(ECS& ecs, f32 dt, bool advance)
	{
		KOI_SCOPE("Animation");

		Engine&        engine = Engine::Get();
		AssetRegistry& assets = engine.GetSubsystem<AssetRegistry>();

		for (auto& [id, loaded] : m_loaded)
		{
			loaded.Used = false;
		}

		ecs.Each<Animator>([&](Animator& animator)
		{
			const Loaded*        loaded   = animator.Clip.is_nil() ? nullptr : &Resolve(animator.Clip);
			const AnimationClip* clip     = loaded ? assets.Cache<AnimationClip>().Get(loaded->Clip) : nullptr;
			const Skeleton*      skeleton = loaded ? assets.Cache<Skeleton>().Get(loaded->Skeleton) : nullptr;
			if (!clip || !skeleton)
			{
				animator.Pose->clear();
				*animator.Duration = 0.0f;
				return;
			}

			f32& time = *animator.Time;
			*animator.Duration = clip->Duration;
			if (advance && animator.Playing)
			{
				time += dt * animator.Speed;
			}

			if (clip->Duration <= 0.0f)
			{
				time = 0.0f;
			}
			else if (animator.Loop)
			{
				time = std::fmod(time, clip->Duration);
				if (time < 0.0f) time += clip->Duration;
			}
			else
			{
				time = std::clamp(time, 0.0f, clip->Duration);
			}

			m_locals.assign(skeleton->RestPose.begin(), skeleton->RestPose.end());
			clip->Sample(time, m_locals);

			// Parents come first, so one pass reaches model space
			std::vector<Matrix>& pose = *animator.Pose;
			pose.resize(skeleton->JointCount());
			for (u32 j = 0; j < skeleton->JointCount(); ++j)
			{
				const Matrix local  = m_locals[j].ToMatrix();
				const i32    parent = skeleton->Parents[j];
				pose[j] = parent >= 0 ? local * pose[parent] : local;
			}
		});

		GfxDevice& device = engine.GetSubsystem<Renderer>().GetDevice();
		std::erase_if(m_loaded, [&](const auto& entry)
		{
			if (entry.second.Used) return false;
			Release(assets, device, entry.second.Clip, entry.second.Skeleton);
			return true;
		});
	}

	const Skeleton* AnimationPlayer::FindSkeleton(const UUID& clip) const
	{
		const auto it = m_loaded.find(clip);
		return it != m_loaded.end() ? Engine::Get().GetSubsystem<AssetRegistry>().Cache<Skeleton>().Get(it->second.Skeleton) : nullptr;
	}

	AnimationPlayer::Loaded& AnimationPlayer::Resolve(const UUID& clipId)
	{
		auto [it, isNew] = m_loaded.try_emplace(clipId);
		Loaded& loaded = it->second;
		loaded.Used = true;
		if (!isNew) return loaded;

		Engine&        engine = Engine::Get();
		GfxDevice&     device = engine.GetSubsystem<Renderer>().GetDevice();
		AssetRegistry& assets = engine.GetSubsystem<AssetRegistry>();

		const AssetIndexEntry* clipEntry = assets.Index().Find(clipId);
		if (!clipEntry)
		{
			KOI_LOG(Scene, Warn, "An Animator wants animation {}, which isn't in the project anymore", utils::ToString(clipId));
			return loaded;
		}

		loaded.Clip = assets.Cache<AnimationClip>().Acquire(device, AssetKey(clipEntry->VirtualPath));
		const AnimationClip* clip = assets.Cache<AnimationClip>().Get(loaded.Clip);
		if (!clip) return loaded;

		const AssetIndexEntry* skeletonEntry = assets.Index().Find(clip->SkeletonId);
		if (!skeletonEntry)
		{
			KOI_LOG(Scene, Warn, "{} wants skeleton {}, which isn't in the project anymore", clipEntry->VirtualPath, utils::ToString(clip->SkeletonId));
			return loaded;
		}

		loaded.Skeleton = assets.Cache<Skeleton>().Acquire(device, AssetKey(skeletonEntry->VirtualPath));
		return loaded;
	}
}
