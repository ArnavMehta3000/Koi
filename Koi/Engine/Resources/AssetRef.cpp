#include "Koi/Engine/Resources/AssetRef.h"
#include "Koi/Engine/Graphics/Renderer.h"
#include "Koi/Engine/Logging/Logger.h"
#include "Koi/Engine/Resources/AssetRegistry.h"
#include "Koi/Engine/Runtime/Engine.h"

namespace koi
{
	namespace
	{
		AssetRegistry& Assets() { return GEngine->GetSubsystem<AssetRegistry>(); }

		template<typename T>
		AssetCache<T>& Cache() { return Assets().Cache<T>(); }
	}

	template<typename T>
	AssetRef<T>::AssetRef(const AssetRef& other)
		: m_handle(other.m_handle ? Cache<T>().AddRef(other.m_handle) : AssetHandle<T>{})
	{
	}

	template<typename T>
	AssetRef<T>::~AssetRef()
	{
		if (m_handle && GEngine) Cache<T>().Release(m_handle);
	}

	template<typename T>
	AssetRef<T> AssetRef<T>::Load(std::string_view idOrPath)
	{
		AssetRef ref;
		std::string path(idOrPath);
		if (const UUID id = utils::UUIDFromString(idOrPath); !id.is_nil())
		{
			const AssetIndexEntry* entry = Assets().Index().Find(id);
			if (!entry)
			{
				KOI_LOG(Assets, Warn, "{} {} isn't in the project anymore. Using the fallback", AssetTraits<T>::Name, idOrPath);
				ref.m_handle = Cache<T>().AcquireFallback();
				return ref;
			}
			path = entry->VirtualPath;
		}

		ref.m_handle = Cache<T>().Acquire(GEngine->GetSubsystem<Renderer>().GetDevice(), AssetKey(std::move(path)));
		return ref;
	}

	template<typename T>
	const T* AssetRef<T>::Get() const
	{
		return m_handle ? Cache<T>().Get(m_handle) : nullptr;
	}

	template<typename T>
	AssetKey AssetRef<T>::GetKey() const
	{
		return m_handle ? Cache<T>().GetKey(m_handle) : AssetKey();
	}

	template<typename T>
	std::string_view AssetRef<T>::GetPath() const
	{
		return m_handle ? Cache<T>().GetPath(m_handle) : std::string_view();
	}

	template<typename T>
	UUID AssetRef<T>::GetId() const
	{
		const AssetIndexEntry* entry = m_handle ? Assets().Index().FindByPath(GetPath()) : nullptr;
		return entry ? entry->Id : UUID{};
	}

	template class AssetRef<GPUMesh>;
	template class AssetRef<Material>;
	template class AssetRef<PrefabTemplate>;
}
