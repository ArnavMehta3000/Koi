#pragma once
#include "Koi/Engine/Core/Handle.h"

namespace koi
{
	struct GPUMesh;
	struct GPUTexture;
	struct Material;
	struct Skeleton;
	struct AnimationClip;

	template<typename T>
	using AssetHandle = Handle<T>;

	using MeshHandle       = AssetHandle<GPUMesh>;
	using GPUTextureHandle = AssetHandle<GPUTexture>;
	using MaterialHandle   = AssetHandle<Material>;
	using SkeletonHandle   = AssetHandle<Skeleton>;
	using AnimationHandle  = AssetHandle<AnimationClip>;
}
