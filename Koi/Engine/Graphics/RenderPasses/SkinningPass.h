#pragma once
#include "Koi/Engine/Content/Shaders/Interop/Mesh.hlsli"
#include "Koi/Engine/Graphics/RenderFeature.h"
#include "Koi/Engine/RHI/GpuFrameBuffer.h"
#include <vector>

namespace koi
{
	class AssetRegistry;
	class GfxDevice;
	class RenderScene;

	// Poses every skinned object's vertices on the GPU
	class SkinningPass : NonCopyable
	{
	public:
		static constexpr std::string_view kName = "Skinning";

		struct Config
		{
			GfxDevice*           Device = nullptr;
			const AssetRegistry* Assets = nullptr;
		};

		explicit SkinningPass(const Config& config);
		void Record(RenderGraph& graph, const RenderView& view, const RenderScene& scene);

	private:
		Config m_config;

		GpuFrameBuffer<BoneMatrix> m_bones;
		std::vector<BoneMatrix>    m_boneData;
	};
}
