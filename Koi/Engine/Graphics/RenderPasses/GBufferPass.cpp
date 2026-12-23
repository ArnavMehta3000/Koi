#include "Koi/Engine/Graphics/RenderPasses/GBufferPass.h"
#include "Koi/Engine/Core/Assert.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/Graphics/RenderScene.h"
#include "Koi/Engine/Graphics/Camera.h"
#include "Koi/Engine/Graphics/GPUMesh.h"
#include "Koi/Engine/RHI/Device.h"

namespace koi
{
	GBufferPass::GBufferPass(const Config& config)
		: m_config(config)
	{
		ZoneScoped;
		KOI_ASSERT(config.Device && config.DefaultPipeline, "GBufferPass requires a device and a default pipeline");

		m_objects.Init(*m_config.Device, BufferUsage::Storage, 64, "GBuffer PerObjectData");
	}

	void GBufferPass::Record(RenderGraph& graph, const RenderView& view, const RenderScene& scene)
	{
		ZoneScoped;
		const Camera& camera = *view.Camera;
		const u32     width  = view.Target.Width;
		const u32     height = view.Target.Height;

		// Formats must match the shader's SV_Target outputs
		const auto target = [&](Format format, std::string_view name)
		{
			return graph.CreateTexture(TextureDesc{ .Width = width, .Height = height, .Format = format }, name);
		};

		GBufferData out
		{
			.Albedo   = target(Format::R8G8B8A8_UNORM_SRGB, "Albedo"),
			.Normals  = target(Format::R16G16_UNORM,        "Normals"),
			.Material = target(Format::R8G8B8A8_UNORM,      "Material"),
		};
		RGTexture depth = target(Format::D32_FLOAT, "Depth");
		RGTexture hdr   = target(Format::R16G16B16A16_FLOAT, "HDRColor");  // emissive goes straight in

		const SkinnedVertices* skinned = graph.GetBlackboard().TryGet<SkinnedVertices>();
		m_skinned = skinned ? *skinned : SkinnedVertices{};

		graph.AddPass<RasterPass>("GBuffer",
			[&](RGBuilder& b)
			{
				for (const RGBuffer posed : m_skinned.Buffers)
				{
					b.Read(posed);
				}

				out.Albedo   = b.ColorTarget(out.Albedo,   LoadOp::Clear);
				out.Normals  = b.ColorTarget(out.Normals,  LoadOp::Clear);
				out.Material = b.ColorTarget(out.Material, LoadOp::Clear);
				hdr          = b.ColorTarget(hdr,          LoadOp::Clear);
				depth        = b.DepthTarget(depth,        LoadOp::Clear);
			},
			[this, &scene, &camera, materials = graph.GetBlackboard().Get<ViewData>().Materials](RasterContext& ctx) { Draw(ctx, scene, camera, materials); });

		RGBlackboard& bb = graph.GetBlackboard();
		bb.Add(out);
		bb.Add(SceneDepth{ .Depth = depth });
		bb.Add(SceneColor{ .Color = hdr });
	}

	void GBufferPass::Draw(RasterContext& ctx, const RenderScene& scene, const Camera& camera, u64 materials)
	{
		ZoneScoped;
		const u32 frameSlot = m_config.Device->GetFrameSlot();

		constexpr GatherDesc kGather{};
		scene.Gather(kGather, CullVolume::FromCamera(camera.View, camera.Projection), m_gather);
		FrameStats::Count("GBuffer Draws",  i64(m_gather.Draws.size()));
		FrameStats::Count("GBuffer Culled", i64(m_gather.Culled));
		if (m_gather.Draws.empty()) return;

		const u64 objects = m_objects.Upload(frameSlot, std::span<const PerObjectData>(m_gather.Objects));

		// Draws arrive sorted by (pipeline, mesh), so both only rebind when they change.
		// A draw with no pipeline of its own gets the standard G-buffer one
		const GPUMesh*        boundMesh     = nullptr;
		const RasterPipeline* boundPipeline = nullptr;
		bool                  pipelineOk    = false;

		for (const MeshDrawItem& item : m_gather.Draws)
		{
			const RasterPipeline* pipeline = item.Pipeline ? item.Pipeline : m_config.DefaultPipeline;
			if (pipeline != boundPipeline)
			{
				pipelineOk    = ctx.SetPipeline(*pipeline);
				boundPipeline = pipeline;
				if (pipelineOk)
				{
					ctx.SetBuffer(1, objects);
					ctx.SetBuffer(2, materials);
				}
			}
			if (!pipelineOk) continue;

			if (item.Mesh != boundMesh)
			{
				ctx.SetIndexBuffer(item.Mesh->IndexBuffer);
				boundMesh = item.Mesh;
			}

			const GPUMeshDraw& d     = *item.Draw;
			const RGBuffer     posed = m_skinned.For(item.SceneObject);
			ctx.SetBuffer(0, posed ? ctx.Address(posed) : item.Mesh->VertexAddress);
			ctx.SetRootConstants(DrawRootConstants
			{
				.ObjectIndex   = item.ObjectIndex,
				.MaterialIndex = item.MaterialSlot,
				.VertexOffset  = static_cast<u32>(d.VertexOffset),
			});
			ctx.DrawIndexed(d.IndexCount, 1, d.IndexOffset, 0);
		}
	}
}
