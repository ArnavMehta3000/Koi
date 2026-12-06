#pragma once
#include "Koi/Engine/Assets/AssetFile.h"

namespace koi
{
	namespace AnimationChunk
	{
		inline constexpr u32 Header   = utils::FourCC("ANHD");  // AnimationHeader
		inline constexpr u32 Channels = utils::FourCC("ACHN");  // AnimationChannel[]
		inline constexpr u32 Times    = utils::FourCC("ATIM");  // f32[] key times in seconds, every channel's back to back
		inline constexpr u32 Values   = utils::FourCC("AVAL");  // f32[] key values, every channel's back to back
	}

	enum class AnimationPath : u8
	{
		Translation = 0,  // 3 floats per value
		Rotation,         // 4 floats per value, quaternion x, y, z, w
		Scale,            // 3 floats per value
	};

	enum class AnimationInterpolation : u8
	{
		Step = 0,
		Linear,       // rotations slerp
		CubicSpline,  // 3 values per key: in-tangent, value, out-tangent
	};

	struct AnimationHeader
	{
		std::array<byte, 16> Skeleton     = {};  // the .kskel whose joints the channels name
		f32                  Duration     = 0.0f;
		u32                  ChannelCount = 0;
		u32                  TimeCount    = 0;
		u32                  ValueCount   = 0;
	};
	static_assert(sizeof(AnimationHeader) == 32 && std::is_trivially_copyable_v<AnimationHeader>);

	struct AnimationChannel
	{
		u32                    Joint         = 0;  // index into the skeleton
		AnimationPath          Path          = AnimationPath::Translation;
		AnimationInterpolation Interpolation = AnimationInterpolation::Linear;
		u16                    Reserved      = 0;
		u32                    KeyCount      = 0;
		u32                    TimeOffset    = 0;  // first key in the Times chunk
		u32                    ValueOffset   = 0;  // first float in the Values chunk
	};
	static_assert(sizeof(AnimationChannel) == 20 && std::is_trivially_copyable_v<AnimationChannel>);
}
