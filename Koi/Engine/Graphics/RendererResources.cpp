#include "Koi/Engine/Graphics/RendererResources.h"
#include "Koi/Engine/Resources/AssetRegistry.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/RHI/Device.h"
#include "Koi/Engine/Logging/Logger.h"
#include "Koi/Engine/Runtime/Engine.h"

namespace koi
{
	namespace
	{
		// Not real files: generated textures, keyed so nothing on disk can collide with them
		constexpr std::string_view kFallbackTextureUri = "koi://fallback/checker";
		constexpr std::string_view kWhiteTextureUri    = "koi://fallback/white";
		constexpr std::string_view kFallbackMeshPath   = "engine://Content/Meshes/Box.kmesh";
	}

	void RendererResources::RegisterFallbackAssets(GfxDevice& device)
	{
		ZoneScoped;
		// Needs the AssetRegistry, which is constructed after the Renderer
		AssetRegistry& assets = Engine::Get().GetSubsystem<AssetRegistry>();

		constexpr i32 kSize = 16;
		constexpr i32 kTile = 4;

		ImageAsset checker
		{
			.Name     = "Fallback",
			.Path     = std::string(kFallbackTextureUri),
			.Width    = kSize,
			.Height   = kSize,
			.Channels = 4,
		};
		checker.Pixels.resize(static_cast<size_t>(kSize) * kSize * 4);

		// Fallback textue: Magenta/Black checkerboard texture
		for (i32 y = 0; y < kSize; ++y)
		{
			for (i32 x = 0; x < kSize; ++x)
			{
				const bool lit = ((x / kTile) + (y / kTile)) % 2 == 0;
				koi::byte* px  = checker.Pixels.data() + (static_cast<size_t>(y) * kSize + x) * 4;

				px[0] = lit ? koi::byte(0xFF) : koi::byte(0x14);
				px[1] = koi::byte(0x00);
				px[2] = lit ? koi::byte(0xFF) : koi::byte(0x14);
				px[3] = koi::byte(0xFF);
			}
		}

		AssetCache<GPUTexture>& textures = assets.Cache<GPUTexture>();
		FallbackTexture = textures.AcquireFrom(device, AssetKey(std::string(kFallbackTextureUri)), checker);
		textures.SetFallback(FallbackTexture);

		// Every material row that binds no albedo samples this, so the shader never reads a null index
		const GPUTexture* checkerTexture = textures.Get(FallbackTexture);
		FallbackTextureSRV = checkerTexture ? checkerTexture->SRVIndex : INVALID_DESCRIPTOR;

		// White 1x1: what a material samples for a slot it leaves unbound
		ImageAsset white{ .Name = "White", .Path = std::string(kWhiteTextureUri), .Width = 1, .Height = 1, .Channels = 4 };
		white.Pixels.assign(4, koi::byte(0xFF));
		WhiteTexture = textures.AcquireFrom(device, AssetKey(std::string(kWhiteTextureUri)), white);
		textures.Pin(WhiteTexture);

		const GPUTexture* whiteTexture = textures.Get(WhiteTexture);
		WhiteTextureSRV = whiteTexture ? whiteTexture->SRVIndex : INVALID_DESCRIPTOR;

		// Fallback mesh: the engine's unit box
		AssetCache<GPUMesh>& meshes = assets.Cache<GPUMesh>();
		FallbackMesh = meshes.Acquire(device, AssetKey(std::string(kFallbackMeshPath)));
		meshes.SetFallback(FallbackMesh);

		KOI_LOG(Render, Debug, "Fallback mesh and texture registered");
	}

	void RendererResources::Shutdown()
	{
		// Pinned in their caches, which shut down first and free them
		FallbackMesh          = {};
		FallbackTexture       = {};
		WhiteTexture          = {};
		WhiteTextureSRV       = INVALID_DESCRIPTOR;
		FallbackTextureSRV    = INVALID_DESCRIPTOR;
	}
}
