#include "Koi/Engine/Graphics/RenderScene.h"
#include "Koi/Engine/Resources/AssetRegistry.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/Graphics/GPUMesh.h"
#include "Koi/Engine/Graphics/GPUTexture.h"
#include "Koi/Engine/Graphics/MaterialTable.h"
#include "Koi/Engine/Graphics/Renderer.h"
#include "Koi/Engine/Logging/Logger.h"
#include "Koi/Engine/Math/Transform.h"
#include "Koi/Engine/Runtime/Engine.h"
#include <algorithm>
#include <utility>

namespace koi
{
	void MeshGatherResult::Clear()
	{
		Objects.clear();
		Draws.clear();
		Culled = 0;
	}

	RenderScene::RenderScene(ECS& ecs)
		: m_ecs(&ecs)
	{
		// Add ECS hooks
		ecs.OnAdd<MeshRef>([this](Entity e, MeshRef&)     { m_objects.Add(e, RenderObject{ .Owner = e }); });
		ecs.OnRemove<MeshRef>([this](Entity e, MeshRef&)  { m_objects.Remove(e); });

		ecs.OnAdd<Light>([this](Entity e, Light&)         { m_lights.Add(e, RenderLight{ .Owner = e }); });
		ecs.OnRemove<Light>([this](Entity e, Light&)      { m_lights.Remove(e); });
	}

	RenderScene::~RenderScene()
	{
		if (!m_skyImage) return;

		Engine& engine = Engine::Get();
		engine.GetSubsystem<AssetRegistry>().Cache<GPUTexture>().Release(engine.GetSubsystem<Renderer>().GetDevice(), m_skyImage);
	}

	void RenderScene::SyncSky()
	{
		m_sky.reset();
		m_ecs->Each<const Sky>([&](const Sky& sky)
		{
			if (!m_sky)
			{
				m_sky = RenderSky{ .Data = sky };
			}
		});

		const UUID id = m_sky ? m_sky->Data.Image : UUID{};
		if (id != m_skyImageId)  // Resource mismatch, create/acquire other (newly set) texture
		{
			Engine&                 engine   = Engine::Get();
			GfxDevice&              device   = engine.GetSubsystem<Renderer>().GetDevice();
			AssetRegistry&          assets   = engine.GetSubsystem<AssetRegistry>();
			AssetCache<GPUTexture>& textures = assets.Cache<GPUTexture>();

			if (m_skyImage)
			{
				textures.Release(device, std::exchange(m_skyImage, {}));
			}
			m_skyImageId = id;

			if (const AssetIndexEntry* entry = id.is_nil() ? nullptr : assets.Index().Find(id))
			{
				m_skyImage = textures.Acquire(device, AssetKey(entry->VirtualPath));
			}
			else if (!id.is_nil())
			{
				KOI_LOG(Scene, Warn, "The sky wants texture {}, which isn't in the project anymore", utils::ToString(id));
			}
		}

		if (m_sky) m_sky->Image = m_skyImage;
	}

	void RenderScene::SyncBones(RenderObject& object, const GPUMesh* mesh)
	{
		const Animator* animator = object.Owner.TryGet<const Animator>();
		if (!mesh || mesh->Bones.empty() || !animator || animator->Pose->empty())
		{
			object.Bones.clear();
			return;
		}

		const std::vector<Matrix>& pose = *animator->Pose;
		object.Bones.resize(mesh->Bones.size());
		for (size_t i = 0; i < mesh->Bones.size(); ++i)
		{
			const MeshBone& bone = mesh->Bones[i];
			object.Bones[i] = bone.Joint < pose.size() ? bone.InverseBind * pose[bone.Joint] : Matrix::Identity;
		}
	}

	void RenderScene::Sync()
	{
		KOI_SCOPE("RenderScene Sync");

		const AssetCache<GPUMesh>& meshes = Engine::Get().GetSubsystem<AssetRegistry>().Cache<GPUMesh>();
		m_bounds = BoundingBox{ {}, {} };

		m_postProcess = PostProcess{};
		bool foundPost = false;
		m_ecs->Each<const PostProcess>([&](const PostProcess& post)
		{
			if (!std::exchange(foundPost, true)) m_postProcess = post;
		});

		SyncSky();

		for (RenderObject& object : m_objects.All())
		{
			const Entity e = object.Owner;
			object.Mesh = e.Get<const MeshRef>().Handle;

			const MaterialRef* material = e.TryGet<const MaterialRef>();
			object.Material = material ? material->Handle : MaterialHandle{};

			// No WorldTransform until the first propagation; draw it at the origin until then
			const WorldTransform* world = e.TryGet<const WorldTransform>();
			object.World = world ? world->World : Matrix::Identity;

			const GPUMesh* mesh = meshes.Get(object.Mesh);
			SyncBones(object, mesh);
			if (mesh && !math::IsSingular(object.World))
			{
				BoundingBox worldBounds;
				mesh->Bounds.Transform(worldBounds, object.World);
				math::MergeBounds(m_bounds, worldBounds);
			}
		}

		for (RenderLight& light : m_lights.All())
		{
			const Entity e = light.Owner;
			light.Data = e.Get<const Light>();

			const WorldTransform* world = e.TryGet<const WorldTransform>();
			light.Position  = world ? world->Position : Vector3::Zero;
			light.Direction = Matrix::CreateFromQuaternion(world ? world->Rotation : Quaternion::Identity).Forward();
			light.Direction.Normalize();
		}

		FrameStats::Count("Render Objects", static_cast<i64>(m_objects.All().size()));
		FrameStats::Count("Render Lights",  static_cast<i64>(m_lights.All().size()));
	}

	void RenderScene::Gather(const GatherDesc& desc, const CullVolume& volume, MeshGatherResult& out) const
	{
		ZoneScoped;
		out.Clear();

		AssetRegistry&              assets    = Engine::Get().GetSubsystem<AssetRegistry>();
		const AssetCache<GPUMesh>&  meshes    = assets.Cache<GPUMesh>();
		const AssetCache<Material>& materials = assets.Cache<Material>();

		const std::span<const RenderObject> objects = m_objects.All();
		for (u32 objectSlot = 0; objectSlot < objects.size(); ++objectSlot)
		{
			const RenderObject& object = objects[objectSlot];
			if (!object.Flags.HasAll(desc.Require) || object.Flags.HasAny(desc.Exclude)) continue;
			if ((object.Layers & desc.Layers) == 0) continue;

			const GPUMesh* mesh = meshes.Get(object.Mesh);
			if (!mesh) continue;

			// Zero scale draws nothing
			if (math::IsSingular(object.World)) continue;

			// A MaterialRef on the entity wins over whatever the mesh's sidecar bound
			const Material* override = materials.Get(object.Material);

			// The transform is only pushed once a submesh survives, so a fully culled entity costs nothing in the object buffer
			u32 objectIndex = ~0u;

			for (const GPUMeshDraw& draw : mesh->DrawItems)
			{
				BoundingBox worldBounds;
				draw.Bounds.Transform(worldBounds, object.World);

				// A posed mesh can reach outside its bind-pose bounds, so it isn't culled for now
				if (object.Bones.empty() && !volume.Intersects(worldBounds))
				{
					++out.Culled;
					continue;
				}

				if (objectIndex == ~0u)
				{
					objectIndex = static_cast<u32>(out.Objects.size());
					out.Objects.push_back(PerObjectData
					{
						.World        = object.World,
						.NormalMatrix = desc.Normals ? object.World.Invert().Transpose() : Matrix::Identity,
					});
				}

				const Material* material = override;
				if (!material && draw.MaterialSlot < mesh->Materials.size())
				{
					material = materials.Get(mesh->Materials[draw.MaterialSlot]);
				}

				out.Draws.push_back(MeshDrawItem
				{
					.Mesh         = mesh,
					.Draw         = &draw,
					.ObjectIndex  = objectIndex,
					.SceneObject  = objectSlot,
					.Pipeline     = material ? material->Pipeline  : nullptr,
					.MaterialSlot = material ? material->TableSlot : MaterialTable::kFallbackSlot,
					.Masked       = material && material->IsMasked(),
					.DoubleSided  = material && material->DoubleSided,
				});
			}
		}

		if (!desc.Sort) return;

		// Sort by pipeline first (to set PSO), then mesh (to set IB)
		std::ranges::sort(out.Draws, [](const MeshDrawItem& a, const MeshDrawItem& b)
		{
			if (a.Pipeline != b.Pipeline)
				return std::less<>{}(a.Pipeline, b.Pipeline);

			return std::less<>{}(a.Mesh, b.Mesh);
		});
	}
}
