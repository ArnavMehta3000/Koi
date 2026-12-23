#include "Koi/Engine/Graphics/RenderPasses/ShadowPass.h"
#include "Koi/Engine/Core/Assert.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/ECS/Components.h"
#include "Koi/Engine/Graphics/RenderScene.h"
#include "Koi/Engine/Graphics/GPUMesh.h"
#include "Koi/Engine/RHI/Device.h"

namespace koi
{
	namespace
	{
		// Raster-stage depth bias pushes fragments away from the light, which removes most acne for free
		constexpr RasterPipeline MakeShadow(bool masked, bool doubleSided)
		{
			return
			{
				.VertexShader = ShaderRef("engine://Content/Shaders/ShadowVS", masked ? "ALPHA_TEST=1" : "ALPHA_TEST=0"),
				.PixelShader  = masked ? ShaderRef("engine://Content/Shaders/ShadowMaskedPS") : ShaderRef(),
				.Rasterizer   =
				{
					.CullMode             = doubleSided ? CullMode::None : CullMode::Back,
					.DepthBias            = 100,
					.SlopeScaledDepthBias = 2.0f,
				},
			};
		}

		// Indexed [masked][double sided]
		constexpr RasterPipeline kShadow[2][2] =
		{
			{ MakeShadow(false, false), MakeShadow(false, true) },
			{ MakeShadow(true,  false), MakeShadow(true,  true) },
		};
	}

	ShadowPass::ShadowPass(const Config& config)
		: m_config(config)
	{
		ZoneScoped;
		KOI_ASSERT(config.Device, "ShadowPass requires a valid GfxDevice");

		m_lightView.Init(*m_config.Device, BufferUsage::Constant, 1,  "Shadow ViewConstants");
		m_objects.Init  (*m_config.Device, BufferUsage::Storage,  64, "Shadow PerObjectData");
	}

	void ShadowPass::Record(RenderGraph& graph, const RenderView&, const RenderScene& scene)
	{
		ZoneScoped;
		const ViewData& camera = graph.GetBlackboard().Get<ViewData>();
		ViewConstants   light  = camera.Constants;
		m_hasShadow = ComputeLightMatrix(scene, light);
		if (!m_hasShadow) return;

		const u64 lightView = m_lightView.Upload(m_config.Device->GetFrameSlot(), light);

		RGTexture shadowMap = graph.CreateTexture(TextureDesc
		{
			.Width  = m_config.Resolution,
			.Height = m_config.Resolution,
			.Format = Format::D32_FLOAT,
		}, "ShadowMap");

		const SkinnedVertices* skinned = graph.GetBlackboard().TryGet<SkinnedVertices>();
		m_skinned = skinned ? *skinned : SkinnedVertices{};

		// Cleared even with nothing to draw: Lighting samples the map whenever it exists
		graph.AddPass<RasterPass>("Shadow",
			[&](RGBuilder& b)
			{
				shadowMap = b.DepthTarget(shadowMap, LoadOp::Clear);
				for (const RGBuffer posed : m_skinned.Buffers)
				{
					b.Read(posed);
				}
			},
			[this, &scene, lightView, materials = camera.Materials](RasterContext& ctx) { Draw(ctx, scene, lightView, materials); });

		graph.GetBlackboard().Add(ShadowData{ .ShadowMap = shadowMap, .LightViewProjection = m_lightViewProjection });
	}

	bool ShadowPass::ComputeLightMatrix(const RenderScene& scene, ViewConstants& constants)
	{
		// Returns false when there is no caster

		ZoneScoped;

		Vector3 lightDir;
		Vector3 center;
		f32     radius = 0.0f;
		bool    found  = false;

		for (const RenderLight& light : scene.GetLights())
		{
			if (!light.Data.CastsShadows || light.Data.Type != LightType::Directional) continue;

			lightDir = light.Direction;
			center   = light.Position;
			radius   = light.Data.ShadowExtent;
			found    = true;
			break;
		}

		if (!found) return false;

		// No extent on the light: fit the box to the scene's bounding sphere
		// Texel density falls off as the scene grows
		if (radius <= 0.0f)
		{
			const BoundingBox& bounds = scene.GetBounds();
			if (math::IsEmpty(bounds)) return false;  // nothing loaded yet

			center = Vector3(bounds.Center);
			radius = math::BoundsRadius(bounds);
		}

		const Vector3 eye = center - lightDir * (radius * 2.0f);

		// Any up vector works except one parallel to the light
		const Vector3 up = (lightDir.y > 0.99f || lightDir.y < -0.99f) ? Vector3::Right : Vector3::Up;

		const Matrix view = Matrix::CreateLookAt(eye, center, up);
		const Matrix proj = Matrix::CreateOrthographic(radius * 2.0f, radius * 2.0f, 0.0f, radius * 4.0f);

		const f32 resolution = static_cast<f32>(m_config.Resolution);
		ViewData::Aim(constants, view, proj, Vector2(resolution, resolution), 0.0f, radius * 4.0f);
		m_lightViewProjection = constants.ViewProjection;

		// The ortho volume as a world-space box. BoundingFrustum only understands perspective
		// projections, so a directional light has to cull against a box instead
		BoundingOrientedBox volume;
		BoundingOrientedBox::CreateFromBoundingBox(volume,
			BoundingBox(
				Vector3(0.0f, 0.0f, -radius * 2.0f),
				Vector3(radius, radius, radius * 2.0f)));

		volume.Transform(volume, constants.InvView);

		m_cullVolume = CullVolume(volume);
		return true;
	}

	void ShadowPass::Draw(RasterContext& ctx, const RenderScene& scene, u64 lightView, u64 materials)
	{
		ZoneScoped;
		const u32 frameSlot = m_config.Device->GetFrameSlot();

		// Depth-only, so the normal matrix is never needed
		constexpr GatherDesc kGather{ .Require = RenderFlag::CastsShadow, .Normals = false };
		scene.Gather(kGather, m_cullVolume, m_gather);
		FrameStats::Count("Shadow Draws",  i64(m_gather.Draws.size()));
		FrameStats::Count("Shadow Culled", i64(m_gather.Culled));
		if (m_gather.Draws.empty()) return;

		const u64 objects = m_objects.Upload(frameSlot, std::span<const PerObjectData>(m_gather.Objects));

		ctx.SetViewConstants(lightView);

		const GPUMesh*        boundMesh     = nullptr;
		const RasterPipeline* boundPipeline = nullptr;
		bool                  pipelineOk    = false;

		for (const MeshDrawItem& item : m_gather.Draws)
		{
			KOI_ASSERT(item.Mesh, "Invalid mesh pointer");

			const RasterPipeline* pipeline = &kShadow[item.Masked][item.DoubleSided];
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

			if (item.Mesh && item.Mesh != boundMesh)
			{
				ctx.SetIndexBuffer(item.Mesh->IndexBuffer);
				boundMesh = item.Mesh;
			}

			const GPUMeshDraw& d = *item.Draw;

			if (item.Mesh)  [[likely]]
			{
				const RGBuffer posed = m_skinned.For(item.SceneObject);
				ctx.SetBuffer(0, posed ? ctx.Address(posed) : item.Mesh->VertexAddress);
			}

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
