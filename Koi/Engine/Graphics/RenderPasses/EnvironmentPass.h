#pragma once
#include "Koi/Engine/Assets/AssetHandles.h"
#include "Koi/Engine/Graphics/RenderFeature.h"
#include <optional>

namespace koi
{
	class  AssetRegistry;
	class  GfxDevice;
	class  Renderer;
	struct RendererResources;

	// Bake sky into env cube
	class EnvironmentPass : NonCopyable
	{
	public:
		static constexpr std::string_view kName = "Environment";

		struct Config
		{
			GfxDevice*               Device    = nullptr;
			const RendererResources* Resources = nullptr;
			const AssetRegistry*     Assets    = nullptr;
			const Renderer*          Renderer  = nullptr;
		};

		explicit EnvironmentPass(const Config& config) : m_config(config) {}
		~EnvironmentPass();

		void Record(RenderGraph& graph, const RenderView& view, const RenderScene& scene);

	private:
		struct BakeKey
		{
			GPUTextureHandle Image;
			bool             Loaded   = false;  // the white fallback bakes until the image streams in
			f32              Rotation = 0.0f;
			u32              Shaders  = 0;      // Renderer::GetShaderGeneration, so F5 re-bakes

			bool operator==(const BakeKey&) const = default;
		};

		Config                 m_config;
		TextureHandle          m_cube;
		TextureHandle          m_specularCube;
		BufferHandle           m_irradianceSH;
		std::optional<BakeKey> m_baked;
		std::optional<BakeKey> m_projected;    // what m_irradianceSH was projected from
		std::optional<BakeKey> m_prefiltered;  // what m_specularCube was filtered from
	};
}
