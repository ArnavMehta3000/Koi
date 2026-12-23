#include "Koi/Engine/Graphics/RenderPasses/SkinningPass.h"
#include "Koi/Engine/Core/Assert.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/Graphics/GPUMesh.h"
#include "Koi/Engine/Graphics/RenderScene.h"
#include "Koi/Engine/Resources/AssetRegistry.h"
#include "Koi/Engine/RHI/Device.h"

namespace koi
{
	namespace
	{
		constexpr ComputePipeline kSkinning{ .ComputeShader = "engine://Content/Shaders/SkinningCS" };

		struct SkinJob
		{
			SkinningRootConstants Constants;
			u64                   Vertices = 0;  // the bind pose
			u64                   Skin     = 0;
			RGBuffer              Output;
		};
	}

	SkinningPass::SkinningPass(const Config& config)
		: m_config(config)
	{
		KOI_ASSERT(config.Device && config.Assets, "SkinningPass requires a device and the asset registry");
		m_bones.Init(*m_config.Device, BufferUsage::Storage, 256, "Skinning Bones");
	}

	void SkinningPass::Record(RenderGraph& graph, const RenderView&, const RenderScene& scene)
	{
		ZoneScoped;

		const std::span<const RenderObject> objects = scene.GetObjects();
		const AssetCache<GPUMesh>&          meshes  = m_config.Assets->Cache<GPUMesh>();

		SkinnedVertices      out;
		std::vector<SkinJob> jobs;
		m_boneData.clear();

		for (u32 i = 0; i < objects.size(); ++i)
		{
			const RenderObject& object = objects[i];
			if (object.Bones.empty()) continue;

			const GPUMesh* mesh = meshes.Get(object.Mesh);
			if (!mesh || !mesh->SkinAddress || object.Bones.size() != mesh->Bones.size()) continue;

			jobs.push_back(SkinJob
			{
				.Constants =
				{
					.BoneOffset  = static_cast<u32>(m_boneData.size()),
					.VertexCount = mesh->VertexCount,
				},
				.Vertices = mesh->VertexAddress,
				.Skin     = mesh->SkinAddress,
				.Output   = graph.CreateBuffer(BufferDesc{ .Size = u64(mesh->VertexCount) * sizeof(Vertex), .Stride = sizeof(Vertex) }, "SkinnedVertices"),
			});

			for (const Matrix& bone : object.Bones)
			{
				m_boneData.push_back(BoneMatrix{ .Transform = bone });
			}

			if (out.SlotOfObject.empty()) out.SlotOfObject.assign(objects.size(), ~0u);
			out.SlotOfObject[i] = static_cast<u32>(jobs.size() - 1);
		}

		FrameStats::Count("Skinned Objects", static_cast<i64>(jobs.size()));
		if (jobs.empty()) return;

		const u64 bones = m_bones.Upload(m_config.Device->GetFrameSlot(), std::span<const BoneMatrix>(m_boneData));

		graph.AddPass<ComputePass>("Skinning",
			[&](RGBuilder& b)
			{
				for (SkinJob& job : jobs)
				{
					job.Output = b.Write(job.Output);
				}
			},
			[jobs, bones](ComputeContext& ctx)
			{
				if (!ctx.SetPipeline(kSkinning)) return;

				ctx.SetBuffer(2, bones);
				const auto& group = ctx.GetThreadGroup();
				for (const SkinJob& job : jobs)
				{
					ctx.SetBuffer(0, job.Vertices);
					ctx.SetBuffer(1, job.Skin);
					ctx.SetBuffer(3, job.Output);
					ctx.SetRootConstants(job.Constants);
					ctx.Dispatch((job.Constants.VertexCount + group[0] - 1) / group[0]);
				}
			});

		for (const SkinJob& job : jobs)
		{
			out.Buffers.push_back(job.Output);
		}
		graph.GetBlackboard().Add(std::move(out));
	}
}
