#include "Koi/Engine/Animation/AnimationPlayer.h"
#include "Koi/Engine/Core/Patterns/Match.h"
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
		f32 Wrap(f32 time, f32 length, bool loop)
		{
			if (length <= 0.0f) return 0.0f;
			if (!loop) return std::clamp(time, 0.0f, length);

			time = std::fmod(time, length);
			return time < 0.0f ? time + length : time;
		}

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
		for (auto& [id, loaded] : m_loaded) loaded.Used = false;

		ecs.Each<Animator>([&](Animator& animator)
		{
			const Skeleton* skeleton = std::visit(Match
			{
				[&](const AnimatorClip& source)    { return PoseClip(animator, source, dt, advance); },
				[&](const AnimatorBlend1D& source) { return PoseBlend(animator, source, dt, advance); },
			}, animator.Source);
			if (!skeleton)
			{
				animator.Pose->clear();
				animator.Locals->clear();
				*animator.Duration = 0.0f;
				return;
			}

			ApplyFade(animator, dt);
			*animator.Locals = m_locals;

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

	const Skeleton* AnimationPlayer::PoseClip(Animator& animator, const AnimatorClip& source, f32 dt, bool advance)
	{
		const AnimationClip* clip     = nullptr;
		const Skeleton*      skeleton = source.Clip.is_nil() ? nullptr : Load(source.Clip, clip);
		if (!skeleton) return nullptr;

		f32& time = *animator.Time;
		if (advance && animator.Playing)
		{
			time += dt * animator.Speed;
		}
		time = Wrap(time, clip->Duration, animator.Loop);
		*animator.Duration = clip->Duration;

		m_locals.assign(skeleton->RestPose.begin(), skeleton->RestPose.end());
		clip->Sample(time, m_locals);
		return skeleton;
	}

	const Skeleton* AnimationPlayer::PoseBlend(Animator& animator, const AnimatorBlend1D& source, f32 dt, bool advance)
	{
		// The entries either side of the parameter; past either end, the end one alone
		const f32 parameter = source.Parameter;
		const AnimatorBlendEntry* lo = nullptr;
		const AnimatorBlendEntry* hi = nullptr;
		for (const AnimatorBlendEntry& entry : source.Entries)
		{
			if (entry.Clip.is_nil()) continue;
			Resolve(entry.Clip);  // every entry stays loaded, so moving the parameter never waits on the disk
			if (entry.Threshold <= parameter && (!lo || entry.Threshold > lo->Threshold)) lo = &entry;
			if (entry.Threshold >= parameter && (!hi || entry.Threshold < hi->Threshold)) hi = &entry;
		}
		if (!lo) lo = hi;
		if (!hi) hi = lo;
		if (!lo) return nullptr;

		const AnimationClip* a = nullptr;
		const AnimationClip* b = nullptr;
		const Skeleton* skeleton = Load(lo->Clip, a);
		if (!skeleton) return nullptr;
		if (Load(hi->Clip, b) != skeleton) b = a;  // a clip for another skeleton can't mix in

		const f32 span   = hi->Threshold - lo->Threshold;
		const f32 weight = (b != a && span > 0.0f) ? std::clamp((parameter - lo->Threshold) / span, 0.0f, 1.0f) : 0.0f;
		const f32 length = std::lerp(a->Duration, b->Duration, weight);

		// One phase for both, so a walk and a run put their feet down together
		f32& phase = *animator.Time;
		if (advance && animator.Playing && length > 0.0f)
		{
			phase += dt * animator.Speed / length;
		}
		phase = Wrap(phase, 1.0f, animator.Loop);
		*animator.Duration = length;

		m_locals.assign(skeleton->RestPose.begin(), skeleton->RestPose.end());
		a->Sample(phase * a->Duration, m_locals);
		if (weight > 0.0f)
		{
			m_blendScratch.assign(skeleton->RestPose.begin(), skeleton->RestPose.end());
			b->Sample(phase * b->Duration, m_blendScratch);
			for (size_t j = 0; j < m_locals.size(); ++j)
			{
				m_locals[j] = JointPose::Blend(m_locals[j], m_blendScratch[j], weight);
			}
		}
		return skeleton;
	}

	void AnimationPlayer::ApplyFade(Animator& animator, f32 dt)
	{
		std::vector<JointPose>& from = *animator.FadeFrom;
		if (from.empty()) return;

		// A fade across a skeleton change has nothing to match up, so it just cuts
		*animator.FadeElapsed += dt;
		const f32 t = *animator.FadeLength > 0.0f ? std::clamp(*animator.FadeElapsed / *animator.FadeLength, 0.0f, 1.0f) : 1.0f;
		if (t >= 1.0f || from.size() != m_locals.size())
		{
			from.clear();
			return;
		}

		const f32 eased = t * t * (3.0f - 2.0f * t);
		for (size_t j = 0; j < m_locals.size(); ++j)
		{
			m_locals[j] = JointPose::Blend(from[j], m_locals[j], eased);
		}
	}

	const Skeleton* AnimationPlayer::Load(const UUID& clipId, const AnimationClip*& outClip)
	{
		const Loaded&  loaded = Resolve(clipId);
		AssetRegistry& assets = Engine::Get().GetSubsystem<AssetRegistry>();

		outClip = assets.Cache<AnimationClip>().Get(loaded.Clip);
		return outClip ? assets.Cache<Skeleton>().Get(loaded.Skeleton) : nullptr;
	}

	const Skeleton* AnimationPlayer::FindSkeleton(const Animator& animator) const
	{
		const AssetCache<Skeleton>& skeletons = Engine::Get().GetSubsystem<AssetRegistry>().Cache<Skeleton>();
		const auto Find = [&](const UUID& clip) -> const Skeleton*
		{
			const auto it = m_loaded.find(clip);
			return it != m_loaded.end() ? skeletons.Get(it->second.Skeleton) : nullptr;
		};

		return std::visit(Match
		{
			[&](const AnimatorClip& source) { return Find(source.Clip); },
			[&](const AnimatorBlend1D& source) -> const Skeleton*
			{
				for (const AnimatorBlendEntry& entry : source.Entries)
				{
					if (const Skeleton* skeleton = Find(entry.Clip)) return skeleton;
				}
				return nullptr;
			},
		}, animator.Source);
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
