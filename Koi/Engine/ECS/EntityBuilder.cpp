#include "Koi/Engine/ECS/EntityBuilder.h"
#include "Koi/Engine/ECS/Components.h"
#include <utility>

namespace koi
{
	namespace
	{
		template<typename Ref>
		void SetAssetRef(Entity e, std::string_view virtualPath)
		{
			if (Ref ref{ Ref::Load(virtualPath) }) e.Set<Ref>(std::move(ref));
		}
	}

	EntityBuilder& EntityBuilder::WithMesh(std::string_view virtualPath)
	{
		SetAssetRef<MeshRef>(m_entity, virtualPath);
		return *this;
	}

	EntityBuilder& EntityBuilder::WithMaterial(std::string_view virtualPath)
	{
		SetAssetRef<MaterialRef>(m_entity, virtualPath);
		return *this;
	}

	EntityBuilder& EntityBuilder::At(const Vector3& position)
	{
		m_transform.Position = position;
		m_entity.Set<Transform>(m_transform);
		return *this;
	}

	EntityBuilder& EntityBuilder::Rotated(const Quaternion& rotation)
	{
		m_transform.Rotation = rotation;
		m_entity.Set<Transform>(m_transform);
		return *this;
	}

	EntityBuilder& EntityBuilder::Scaled(const Vector3& scale)
	{
		m_transform.Scale = scale;
		m_entity.Set<Transform>(m_transform);
		return *this;
	}
}
