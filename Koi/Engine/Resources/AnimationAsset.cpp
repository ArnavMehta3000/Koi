#include "Koi/Engine/Resources/AnimationAsset.h"
#include "Koi/Engine/Assets/SkeletonFile.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/Math/Math.h"
#include <algorithm>

namespace koi
{
	static_assert(AssetType<Skeleton>, "AssetTraits<Skeleton> does not satisfy AssetType");
	static_assert(AssetType<AnimationClip>, "AssetTraits<AnimationClip> does not satisfy AssetType");

	namespace
	{
		u32 ComponentsOf(AnimationPath path) { return path == AnimationPath::Rotation ? 4 : 3; }

		Vector4 ReadValue(const std::vector<f32>& values, size_t at, u32 count)
		{
			Vector4 v(0.0f, 0.0f, 0.0f, 0.0f);
			for (u32 i = 0; i < count; ++i)
			{
				(&v.x)[i] = values[at + i];
			}
			return v;
		}
	}

	void AnimationClip::Sample(f32 time, std::span<JointPose> pose) const
	{
		for (const AnimationChannel& channel : Channels)
		{
			if (channel.Joint >= pose.size()) continue;

			const u32  count  = ComponentsOf(channel.Path);
			const bool cubic  = channel.Interpolation == AnimationInterpolation::CubicSpline;
			const u32  stride = count * (cubic ? 3 : 1);

			// A cubic key is in-tangent, value, out-tangent
			const auto Value = [&](u32 key, u32 part) { return ReadValue(Values, channel.ValueOffset + key * stride + part * count, count); };
			const u32 valuePart = cubic ? 1 : 0;

			const std::span<const f32> times(Times.data() + channel.TimeOffset, channel.KeyCount);
			const auto next = std::ranges::upper_bound(times, time);

			Vector4 v;
			if (next == times.begin())
			{
				v = Value(0, valuePart);
			}
			else if (next == times.end())
			{
				v = Value(channel.KeyCount - 1, valuePart);
			}
			else
			{
				const u32 k1 = static_cast<u32>(next - times.begin());
				const u32 k0 = k1 - 1;
				const f32 dt = times[k1] - times[k0];
				const f32 s  = dt > 0.0f ? (time - times[k0]) / dt : 0.0f;

				switch (channel.Interpolation)
				{
					case AnimationInterpolation::Step:
						v = Value(k0, 0);
						break;

					case AnimationInterpolation::Linear:
						if (channel.Path == AnimationPath::Rotation)
						{
							const Quaternion q = Quaternion::Slerp(Quaternion(Value(k0, 0)), Quaternion(Value(k1, 0)), s);
							v = Vector4(q.x, q.y, q.z, q.w);
						}
						else
						{
							v = Vector4::Lerp(Value(k0, 0), Value(k1, 0), s);
						}
						break;

					case AnimationInterpolation::CubicSpline:
					{
						const f32 s2 = s * s;
						const f32 s3 = s2 * s;
						v = Value(k0, 1) * (2.0f * s3 - 3.0f * s2 + 1.0f)
						  + Value(k0, 2) * ((s3 - 2.0f * s2 + s) * dt)
						  + Value(k1, 1) * (-2.0f * s3 + 3.0f * s2)
						  + Value(k1, 0) * ((s3 - s2) * dt);
						break;
					}
				}
			}

			JointPose& joint = pose[channel.Joint];
			switch (channel.Path)
			{
				case AnimationPath::Translation: joint.Translation = Vector3(v.x, v.y, v.z);             break;
				case AnimationPath::Rotation:    joint.Rotation    = math::SafeNormalize(Quaternion(v)); break;
				case AnimationPath::Scale:       joint.Scale       = Vector3(v.x, v.y, v.z);             break;
			}
		}
	}

	Result<std::unique_ptr<Skeleton>> AssetTraits<Skeleton>::Load(const std::string& vfsPath)
	{
		ZoneScoped;

		Result<AssetFile> file = AssetFile::Load(vfsPath);
		if (!file) return std::unexpected(std::move(file.error()));
		if (file->Type() != AssetFileType::Skeleton)
		{
			return Error::Make("it isn't a skeleton, it holds a {}", AssetFile::ToString(file->Type()));
		}

		const SkeletonHeader*                header  = file->ChunkAs<SkeletonHeader>(SkeletonChunk::Header);
		const std::span<const SkeletonJoint> joints  = file->ChunkArray<SkeletonJoint>(SkeletonChunk::Joints);
		const std::span<const byte>          strings = file->ChunkBytes(SkeletonChunk::Strings);
		if (!header || joints.empty() || joints.size() != header->JointCount)
		{
			return Error::Make("its joints don't match its header. Reimport the model");
		}

		auto skeleton = std::make_unique<Skeleton>();
		for (size_t i = 0; i < joints.size(); ++i)
		{
			const SkeletonJoint& joint = joints[i];
			if (joint.Parent < -1 || joint.Parent >= static_cast<i32>(i))
			{
				return Error::Make("joint {} comes before its parent. Reimport the model", i);
			}

			const bool named = static_cast<u64>(joint.NameOffset) + joint.NameLength <= strings.size();
			skeleton->Names.emplace_back(named ? std::string(reinterpret_cast<const char*>(strings.data()) + joint.NameOffset, joint.NameLength) : std::string());
			skeleton->Parents.push_back(joint.Parent);
			skeleton->RestPose.push_back({ Vector3(joint.Translation), math::SafeNormalize(Quaternion(joint.Rotation)), Vector3(joint.Scale) });
		}
		return skeleton;
	}

	Skeleton AssetTraits<Skeleton>::Upload(GfxDevice&, const Source& source) { return source; }
	void AssetTraits<Skeleton>::Destroy(GfxDevice&, Skeleton& resource) { resource = {}; }

	Result<std::unique_ptr<AnimationClip>> AssetTraits<AnimationClip>::Load(const std::string& vfsPath)
	{
		ZoneScoped;

		Result<AssetFile> file = AssetFile::Load(vfsPath);
		if (!file) return std::unexpected(std::move(file.error()));
		if (file->Type() != AssetFileType::Animation)
		{
			return Error::Make("it isn't an animation, it holds a {}", AssetFile::ToString(file->Type()));
		}

		const AnimationHeader*                  header   = file->ChunkAs<AnimationHeader>(AnimationChunk::Header);
		const std::span<const AnimationChannel> channels = file->ChunkArray<AnimationChannel>(AnimationChunk::Channels);
		const std::span<const f32>              times    = file->ChunkArray<f32>(AnimationChunk::Times);
		const std::span<const f32>              values   = file->ChunkArray<f32>(AnimationChunk::Values);
		if (!header || channels.size() != header->ChannelCount || times.size() != header->TimeCount || values.size() != header->ValueCount)
		{
			return Error::Make("its channels and keys don't match its header. Reimport the model");
		}

		for (const AnimationChannel& channel : channels)
		{
			const bool known = channel.Path <= AnimationPath::Scale && channel.Interpolation <= AnimationInterpolation::CubicSpline;
			const u64  perKey = known ? ComponentsOf(channel.Path) * (channel.Interpolation == AnimationInterpolation::CubicSpline ? 3u : 1u) : 0;
			if (!known || channel.KeyCount == 0
				|| static_cast<u64>(channel.TimeOffset) + channel.KeyCount > times.size()
				|| static_cast<u64>(channel.ValueOffset) + channel.KeyCount * perKey > values.size())
			{
				return Error::Make("a channel points outside its keys. Reimport the model");
			}
		}

		auto clip = std::make_unique<AnimationClip>();
		clip->SkeletonId = UUID(header->Skeleton);
		clip->Duration   = header->Duration;
		clip->Channels.assign(channels.begin(), channels.end());
		clip->Times.assign(times.begin(), times.end());
		clip->Values.assign(values.begin(), values.end());
		return clip;
	}

	AnimationClip AssetTraits<AnimationClip>::Upload(GfxDevice&, const Source& source) { return source; }
	void AssetTraits<AnimationClip>::Destroy(GfxDevice&, AnimationClip& resource) { resource = {}; }
}
