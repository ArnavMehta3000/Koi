#pragma once
#include "Koi/Engine/Math/MathTypes.h"

namespace koi
{
	// One joint's transform relative to its parent
	struct JointPose
	{
		Vector3    Translation;
		Quaternion Rotation;
		Vector3    Scale = Vector3::One;

		[[nodiscard]] Matrix ToMatrix() const
		{
			return Matrix::CreateScale(Scale) * Matrix::CreateFromQuaternion(Rotation) * Matrix::CreateTranslation(Translation);
		}

		// t = 0 gives a, 1 gives b; rotations take the short way round
		[[nodiscard]] static JointPose Blend(const JointPose& a, const JointPose& b, f32 t)
		{
			return JointPose
			{
				.Translation = Vector3::Lerp(a.Translation, b.Translation, t),
				.Rotation    = Quaternion::Slerp(a.Rotation, b.Rotation, t),
				.Scale       = Vector3::Lerp(a.Scale, b.Scale, t),
			};
		}
	};
}
