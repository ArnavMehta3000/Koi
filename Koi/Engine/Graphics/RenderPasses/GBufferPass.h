#pragma once
#include "Koi/Engine/Graphics/RenderFeature.h"
#include "Koi/Engine/RHI/GpuFrameBuffer.h"
#include "Koi/Engine/Graphics/RenderScene.h"

namespace koi
{
	class  RenderScene;
	class  GfxDevice;
	struct Camera;

	class GBufferPass
	{
	public:
		static constexpr std::string_view kName = "GBuffer";

		struct Config
		{
			GfxDevice*            Device          = nullptr;
			const RasterPipeline* DefaultPipeline = nullptr;  // for draws whose material names none
		};

		explicit GBufferPass(const Config& config);
		void Record(RenderGraph& graph, const RenderView& view, const RenderScene& scene);

	private:
		void Draw(RasterContext& ctx, const RenderScene& scene, const Camera& camera, u64 materials);

	private:
		Config m_config;

		GpuFrameBuffer<PerObjectData> m_objects;
		MeshGatherResult              m_gather;
		SkinnedVertices               m_skinned;  // this frame's, copied off the blackboard
	};
}
