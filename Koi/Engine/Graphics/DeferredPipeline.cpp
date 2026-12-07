#include "Koi/Engine/Graphics/DeferredPipeline.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/Graphics/RenderPasses/AutoExposurePass.h"
#include "Koi/Engine/Graphics/RenderPasses/BlitPass.h"
#include "Koi/Engine/Graphics/RenderPasses/EnvironmentPass.h"
#include "Koi/Engine/Graphics/RenderPasses/GBufferPass.h"
#include "Koi/Engine/Graphics/RenderPasses/LightingPass.h"
#include "Koi/Engine/Graphics/RenderPasses/ShadowPass.h"
#include "Koi/Engine/Graphics/RenderPasses/SkinningPass.h"
#include "Koi/Engine/Graphics/RenderPasses/SkyPass.h"
#include "Koi/Engine/Graphics/RenderPasses/TonemapPass.h"
#include "Koi/Engine/Graphics/Renderer.h"
#include "Koi/Engine/Runtime/Engine.h"

namespace koi
{
	void DeferredPipeline::Build(Renderer& renderer, FeatureList& features)
	{
		ZoneScoped;

		GfxDevice* device               = &renderer.GetDevice();
		RendererResources* defResources = &renderer.GetDefaultResources();
		const AssetRegistry* assets     = &Engine::Get().GetSubsystem<AssetRegistry>();

		// First: every pass that draws meshes reads the posed vertices it publishes
		features.Add<SkinningPass>(SkinningPass::Config{ .Device = device, .Assets = assets });
		features.Add<ShadowPass>(ShadowPass::Config{ .Device = device });

		features.Add<GBufferPass>(GBufferPass::Config
		{
			.Device          = device,
			.DefaultPipeline = &renderer.GetMaterialTemplates().Default()->PipelineFor(false, false),
		});

		// Before Lighting, which reads its irradiance
		features.Add<EnvironmentPass>(EnvironmentPass::Config
		{
			.Device    = device,
			.Resources = defResources,
			.Assets    = assets,
			.Renderer  = &renderer,
		});

		features.Add<LightingPass>(LightingPass::Config{ .Device = device });
		features.Add<SkyPass>();

		features.Add<AutoExposurePass>(AutoExposurePass::Config
		{
			.Device = device,
		});
		features.Add<TonemapPass>();

		features.Add<BlitPass>();
	}
}
