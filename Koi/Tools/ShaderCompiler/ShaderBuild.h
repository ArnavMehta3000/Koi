#pragma once
#include "Koi/Engine/Core/Error.h"
#include "Koi/Engine/Core/Types.h"
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace koi
{
	namespace fs = std::filesystem;

	// One Shaders.toml built into <OutDir>: a .cso + .refl.toml per variant, a Manifest.toml for the runtime
	// and a Build.toml the next build compares against
	struct ShaderBuildDesc
	{
		fs::path    ShadersToml;
		std::string Scheme;     // "engine" or "project"
		fs::path    Root;       // the folder <Scheme>:// points at
		fs::path    EngineDir;  // Koi/Engine, searched for includes after Root
		fs::path    OutDir;
		bool        Force = false;
		u32         Jobs  = 0;  // 0 = one per hardware thread
	};

	struct ShaderBuildReport
	{
		struct Failure
		{
			std::string Name;
			std::string Message;
		};

		u32                      Variants = 0;
		std::vector<std::string> Compiled;  // virtual paths, no extension, of the shaders recompiled
		std::vector<Failure>     Failures;
	};

	class ShaderBuild
	{
	public:
		using ProgressFn = std::function<void(std::string_view name)>;

		// Compiles only what changed
		[[nodiscard]] static Result<ShaderBuildReport> Run(const ShaderBuildDesc& desc, const ProgressFn& onCompile = {});
	};
}
