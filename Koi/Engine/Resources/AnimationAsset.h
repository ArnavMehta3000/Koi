#pragma once
#include "Koi/Engine/Assets/AnimationFile.h"
#include "Koi/Engine/Assets/AssetHandles.h"
#include "Koi/Engine/Assets/AssetTraits.h"
#include "Koi/Engine/Core/UUID.h"
#include "Koi/Engine/Math/MathTypes.h"
#include <span>
#include <string>
#include <vector>

namespace koi
{
	struct JointPose
	{
		Vector3    Translation;
		Quaternion Rotation;
		Vector3    Scale = Vector3::One;

		[[nodiscard]] Matrix ToMatrix() const
		{
			return Matrix::CreateScale(Scale) * Matrix::CreateFromQuaternion(Rotation) * Matrix::CreateTranslation(Translation);
		}
	};

	// A decoded .kskel
	struct Skeleton
	{
		std::vector<std::string> Names;
		std::vector<i32>         Parents;   // every parent comes before its children, -1 for a root
		std::vector<JointPose>   RestPose;  // local to the parent

		[[nodiscard]] u32 JointCount() const { return static_cast<u32>(Parents.size()); }
	};

	// A decoded .kanim
	struct AnimationClip
	{
		UUID                          SkeletonId;
		f32                           Duration = 0.0f;
		std::vector<AnimationChannel> Channels;
		std::vector<f32>              Times;
		std::vector<f32>              Values;

		// Overwrites the joints this clip animates; the others keep what pose already holds
		void Sample(f32 time, std::span<JointPose> pose) const;
	};

	template<>
	struct AssetTraits<Skeleton>
	{
		static constexpr std::string_view Name = "Skeleton";

		using Source = Skeleton;

		static Result<std::unique_ptr<Source>> Load(const std::string& vfsPath);
		static Skeleton Upload(GfxDevice& device, const Source& source);
		static void Destroy(GfxDevice& device, Skeleton& resource);
	};

	template<>
	struct AssetTraits<AnimationClip>
	{
		static constexpr std::string_view Name = "Animation";

		using Source = AnimationClip;

		static Result<std::unique_ptr<Source>> Load(const std::string& vfsPath);
		static AnimationClip Upload(GfxDevice& device, const Source& source);
		static void Destroy(GfxDevice& device, AnimationClip& resource);
	};
}
