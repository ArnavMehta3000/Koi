#pragma once
#include "Koi/Engine/Assets/AssetFile.h"

namespace koi
{
	namespace SkeletonChunk
	{
		inline constexpr u32 Header  = utils::FourCC("SKHD");  // SkeletonHeader
		inline constexpr u32 Joints  = utils::FourCC("JNTS");  // SkeletonJoint[], parents before children
		inline constexpr u32 Strings = utils::FourCC("STRS");  // UTF-8 joint names, referenced by offset
	}

	struct SkeletonHeader
	{
		u32 JointCount = 0;
		u32 Flags      = 0;
	};
	static_assert(sizeof(SkeletonHeader) == 8 && std::is_trivially_copyable_v<SkeletonHeader>);

	// Local rest pose, relative to the parent joint
	struct SkeletonJoint
	{
		i32 Parent         = -1;  // -1 for a root
		u32 NameOffset     = 0;   // into the Strings chunk
		u32 NameLength     = 0;
		f32 Translation[3] = {};
		f32 Rotation[4]    = { 0.0f, 0.0f, 0.0f, 1.0f };  // x, y, z, w
		f32 Scale[3]       = { 1.0f, 1.0f, 1.0f };
	};
	static_assert(sizeof(SkeletonJoint) == 52 && std::is_trivially_copyable_v<SkeletonJoint>);
}
