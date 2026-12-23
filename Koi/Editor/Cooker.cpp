#include "Koi/Editor/Cooker.h"
#include "Koi/Engine/Assets/AssetFile.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/RHI/PipelineCache.h"
#include "Koi/Engine/Graphics/Renderer.h"
#include "Koi/Engine/RHI/ShaderCache.h"
#include "Koi/Engine/RHI/ShaderLibrary.h"
#include "Koi/Engine/IO/VirtualFileSystem.h"
#include "Koi/Engine/Logging/Logger.h"
#include "Koi/Engine/Runtime/Engine.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <system_error>
#include <vector>

namespace koi::editor
{
	namespace
	{
		struct ShaderTally { u32 Ok = 0; u32 Total = 0; };

		// What imports are made from. The game only ever reads Koi's own formats
		constexpr std::string_view kSourceFiles[] =
		{
			".gltf", ".glb", ".bin", ".png", ".jpg", ".jpeg", ".tga", ".bmp", ".tif", ".tiff", ".gif", ".dds", ".hdr",
			".hlsl", ".hlsli", "shaders.toml", ".bento",
		};

		std::string Lower(std::string text)
		{
			std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return text;
		}

		// Binary assets lose their editor-only chunks on the way, source files are left behind
		static void CopyDir(const fs::path& src, const fs::path& dst, std::initializer_list<std::string_view> extraSkips = {})
		{
			ZoneScoped;
			std::error_code ec;
			if (!fs::is_directory(src, ec)) return;

			u32 copied = 0, cooked = 0;
			for (const fs::directory_entry& file : fs::recursive_directory_iterator(src, ec))
			{
				if (!file.is_regular_file()) continue;

				const std::string name = Lower(file.path().filename().string());
				const std::string ext  = Lower(file.path().extension().string());
				const auto matches = [&](std::string_view s) { return s == ext || s == name; };
				if (std::ranges::any_of(kSourceFiles, matches) || std::ranges::any_of(extraSkips, matches)) continue;

				const fs::path target = dst / fs::relative(file.path(), src, ec);
				fs::create_directories(target.parent_path(), ec);

				if (AssetFile::TypeForPath(file.path()) != AssetFileType::Unknown)
				{
					std::ifstream in(file.path(), std::ios::binary | std::ios::ate);
					std::vector<byte> bytes(static_cast<size_t>(in.tellg()));
					in.seekg(0);
					in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));

					const Result<AssetFile> asset = AssetFile::FromBytes(std::move(bytes));
					if (!asset)
					{
						KOI_LOG(Cook, Error, "Cook: left out {}: {}", file.path().string(), asset.error().Message);
						continue;
					}

					const std::vector<byte> stripped = asset->Cooked();
					std::ofstream out(target, std::ios::binary | std::ios::trunc);
					if (!out.write(reinterpret_cast<const char*>(stripped.data()), static_cast<std::streamsize>(stripped.size())))
					{
						KOI_LOG(Cook, Error, "Cook: couldn't write {}", target.string());
						continue;
					}
					++cooked;
					continue;
				}

				if (!fs::copy_file(file.path(), target, fs::copy_options::overwrite_existing, ec))
				{
					KOI_LOG(Cook, Error, "Cook: couldn't copy {}: {}", file.path().string(), ec.message());
					continue;
				}
				++copied;
			}

			KOI_LOG(Cook, Debug, "Cook: {} asset(s) cooked and {} file(s) copied from {}", cooked, copied, src.string());
		}

		// Builds the shaders so they're current, then ships the build output
		static ShaderTally CookShaders(const fs::path& outRoot)
		{
			ZoneScoped;

			Renderer& renderer = GEngine->GetSubsystem<Renderer>();
			ShaderCache&   cache   = renderer.GetShaderCache();
			ShaderLibrary& library = renderer.GetShaderLibrary();
			ShaderTally tally;

			if (const u32 failed = renderer.ReloadShaders(false))
			{
				KOI_LOG(Cook, Error, "Cook: {} shader variant(s) didn't compile, so the cooked game won't have them", failed);
			}

			const auto& shaderPaths = renderer.GetPipelineCache().CollectShaderPaths();
			for (const std::string& virtualPath : shaderPaths)
			{
				tally.Total++;
				if (ShaderLibrary::IsBento(virtualPath) ? library.IsBuilt(virtualPath) : cache.IsBuilt(virtualPath))
				{
					tally.Ok++;
				}
				else
				{
					KOI_LOG(Cook, Error, "Cook: {} isn't built, so the cooked game won't have it", virtualPath);
				}
			}

			for (const auto [scheme, folder] : { std::pair{ "engine", "Engine" }, std::pair{ "project", "Project" } })
			{
				const fs::path dst = outRoot / folder / "Shaders";
				std::error_code ec;
				fs::remove_all(dst, ec);  // so variants dropped since the last cook don't linger

				const auto manifest = VirtualFileSystem::Get().TryResolveToDisk(std::string(scheme) + "://Shaders/Manifest.toml");
				if (manifest && fs::exists(*manifest))
				{
					CopyDir(manifest->parent_path(), dst, { ".pdb", "build.toml" });
				}
				if (!library.Cook(scheme, dst))
				{
					KOI_LOG(Cook, Error, "Cook: couldn't write the Bento shaders to {}", dst.string());
				}
			}

			return tally;
		}
	}

	std::string Cook(const CookRequest& request)
	{
		const auto start = std::chrono::steady_clock::now();
		const fs::path outRoot = request.OutputRoot;

		KOI_LOG(Cook, Debug, "Cook: output = {}", outRoot.string());

		std::error_code ec;
		fs::create_directories(outRoot, ec);

		// Cook layout: <out>/Engine/... and <out>/Project/...
		const fs::path projRoot = outRoot / "Project";

		const ShaderTally shaders = CookShaders(outRoot);

		for (const auto& [name, virtualPath] : request.Scenes)
		{
			if (!VirtualFileSystem::Get().TryResolveToDisk(virtualPath))
			{
				KOI_LOG(Cook, Error, "Cook: scene '{}' -> '{}' does not exist", name, virtualPath);
			}
		}

		// Content keeps its relative paths. The old copy goes first so nothing removed since lingers
		fs::remove_all(outRoot / "Engine" / "Content", ec);
		fs::remove_all(projRoot / "Content", ec);
		CopyDir(request.EngineSource / "Content" / "Meshes",    outRoot / "Engine" / "Content" / "Meshes");
		CopyDir(request.EngineSource / "Content" / "Materials", outRoot / "Engine" / "Content" / "Materials");
		CopyDir(request.ProjectSource / "Content", projRoot / "Content");

		// Copy the project TOML as <out>/Project/Project.koi.toml
		if (fs::exists(request.ProjectFile))
		{
			fs::create_directories(projRoot, ec);
			std::error_code cec;
			fs::copy_file(request.ProjectFile, projRoot / "Project.koi.toml", fs::copy_options::overwrite_existing, cec);
			if (cec)
			{
				KOI_LOG(Cook, Error, "Cook: copy project TOML failed: {}", cec.message());
			}
		}

		std::string status = "Cook: " + std::to_string(shaders.Ok) + "/" + std::to_string(shaders.Total) + " shaders ok";
		const f64 seconds = std::chrono::duration<f64>(std::chrono::steady_clock::now() - start).count();
		KOI_LOG(Cook, Info, "{}, finished in {:.1f} s", status, seconds);
		return status;
	}
}
