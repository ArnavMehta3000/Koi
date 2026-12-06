#include "Koi/Engine/Graphics/RenderPasses/SkinningPass.h"
#include "Koi/Engine/Core/Assert.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/Graphics/GPUMesh.h"
#include "Koi/Engine/Graphics/RenderScene.h"
#include "Koi/Engine/Resources/AssetRegistry.h"
#include "Koi/Engine/RHI/Device.h"
#include "Koi/Engine/Runtime/Engine.h"

namespace koi
{
	namespace
	{
		constexpr ComputePipeline kSkinning{ .ComputeShader = "engine://Content/Shaders/SkinningCS" };

		struct SkinJob
		{
			SkinningRootConstants Constants;
			RGBuffer              Output;
		};
	}

	SkinningPass::SkinningPass(const Config& config)
		: m_config(config)
	{
		KOI_ASSERT(config.Device, "SkinningPass requires a device");
		m_bones.Init(*m_config.Device, BufferUsage::Storage, 256, "Skinning Bones");
	}

	void SkinningPass::Record(RenderGraph& graph, const RenderView&, const RenderScene& scene)
	{
		ZoneScoped;

		const std::span<const RenderObject> objects = scene.GetObjects();
		const AssetCache<GPUMesh>&          meshes  = Engine::Get().GetSubsystem<AssetRegistry>().Cache<GPUMesh>();

		SkinnedVertices      out;
		std::vector<SkinJob> jobs;
		m_boneData.clear();

		for (u32 i = 0; i < objects.size(); ++i)
		{
			const RenderObject& object = objects[i];
			if (object.Bones.empty()) continue;

			const GPUMesh* mesh = meshes.Get(object.Mesh);
			if (!mesh || mesh->SkinBufferSRV == INVALID_DESCRIPTOR || object.Bones.size() != mesh->Bones.size()) continue;

			jobs.push_back(SkinJob
			{
				.Constants =
				{
					.VertexBufferIndex = mesh->VertexBufferSRV,
					.SkinBufferIndex   = mesh->SkinBufferSRV,
					.BoneOffset        = static_cast<u32>(m_boneData.size()),
					.VertexCount       = mesh->VertexCount,
				},
				.Output = graph.CreateBuffer(BufferDesc{ .Size = u64(mesh->VertexCount) * sizeof(Vertex), .Stride = sizeof(Vertex) }, "SkinnedVertices"),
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

		const DescriptorIndex boneBuffer = m_bones.Upload(m_config.Device->GetFrameSlot(), std::span<const BoneMatrix>(m_boneData));

		graph.AddPass<ComputePass>("Skinning",
			[&](RGBuilder& b)
			{
				for (SkinJob& job : jobs)
				{
					job.Output = b.Write(job.Output);
				}
			},
			[jobs, boneBuffer](ComputeContext& ctx)
			{
				if (!ctx.SetPipeline(kSkinning)) return;

				const auto& group = ctx.GetThreadGroup();
				for (const SkinJob& job : jobs)
				{
					SkinningRootConstants constants = job.Constants;
					constants.BoneBufferIndex       = boneBuffer;
					constants.OutputIndex           = ctx.UAV(job.Output);
					ctx.SetRootConstants(constants);
					ctx.Dispatch((constants.VertexCount + group[0] - 1) / group[0]);
				}
			});

		for (const SkinJob& job : jobs)
		{
			out.Buffers.push_back(job.Output);
		}
		graph.GetBlackboard().Add(std::move(out));
	}
}
