#pragma once
#include "Koi/Engine/Assets/AssetCache.h"
#include "Koi/Engine/Assets/AssetIndex.h"
#include "Koi/Engine/Resources/AnimationAsset.h"
#include "Koi/Engine/Resources/MaterialAsset.h"
#include "Koi/Engine/Resources/MeshAsset.h"
#include "Koi/Engine/Resources/PrefabAsset.h"
#include "Koi/Engine/Resources/TextureAsset.h"
#include "Koi/Engine/Graphics/GPUMesh.h"
#include "Koi/Engine/Graphics/GPUTexture.h"
#include <tuple>

namespace koi
{
	// Holds one AssetCache per asset type
	template<AssetType... Ts>
	class AssetRegistryFor : public NonCopyable
	{
	public:
		template<typename T> [[nodiscard]] AssetCache<T>&       Cache()       { return std::get<AssetCache<T>>(m_caches); }
		template<typename T> [[nodiscard]] const AssetCache<T>& Cache() const { return std::get<AssetCache<T>>(m_caches); }

		[[nodiscard]] AssetIndex&       Index()       { return m_index; }
		[[nodiscard]] const AssetIndex& Index() const { return m_index; }

		// The VFS is mounted before the engine exists, so the index can be built straight away
		void Init() { m_index.Rebuild(); }

		// Once per frame, at its end: frees what nothing references any more. Hold a reference to keep an asset loaded
		void Collect(GfxDevice& device)
		{
			ZoneScopedN("Asset Collect");
			(std::get<AssetCache<Ts>>(m_caches).Collect(device), ...);
		}

		void Shutdown(GfxDevice& device)
		{
			(std::get<AssetCache<Ts>>(m_caches).ReleaseAll(device), ...);
		}

	private:
		std::tuple<AssetCache<Ts>...> m_caches;
		AssetIndex                    m_index;
	};

	// A class rather than an alias so it can be forward declared
	class AssetRegistry : public AssetRegistryFor<PrefabTemplate, GPUMesh, GPUTexture, Material, Skeleton, AnimationClip> {};
}
