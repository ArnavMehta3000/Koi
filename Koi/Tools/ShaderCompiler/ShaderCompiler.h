#pragma once
#include "Koi/Engine/Core/Error.h"
#include "Koi/Engine/Core/Types.h"
#include "Koi/Tools/ShaderCompiler/ShaderReflection.h"
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace koi
{
	namespace fs = std::filesystem;

	enum class ShaderDebugInfo : u8
	{
		None,
		Embed,  // inside the .cso, PIX reads it in place
		Pdb,    // a separate <hash>.pdb in PdbDir
	};

	// What Shaders.toml can set per file, shader and variant
	struct ShaderSettings
	{
		u8                       Optimize = 3;  // 0 disables optimization (-Od), 1..3 are -O1..-O3
		ShaderDebugInfo          Debug    = ShaderDebugInfo::None;
		std::vector<std::string> Args;          // appended to dxc's command line

		// Unoptimized in *-debug, debug info embedded everywhere but game-release
		[[nodiscard]] static ShaderSettings ForMode();
	};

	struct ShaderCompileRequest
	{
		fs::path                 Source;
		std::vector<std::string> Defines;      // "NAME=VALUE"
		std::vector<fs::path>    IncludeDirs;  // searched after the including file's folder
		ShaderSettings           Settings = ShaderSettings::ForMode();
		fs::path                 PdbDir;       // where ShaderDebugInfo::Pdb output goes
	};

	struct CompiledShader
	{
		std::vector<byte>     Bytecode;
		ShaderReflection      Reflection;
		std::vector<fs::path> Includes;  // every file pulled in through #include, each once
		std::vector<byte>     Pdb;       // ShaderDebugInfo::Pdb only
		std::string           PdbName;   // dxc names it after the shader hash
	};

	// One dxc instance. Not thread-safe
	class ShaderCompiler : public NonCopyable
	{
	public:
		ShaderCompiler();
		~ShaderCompiler();

		[[nodiscard]] static std::optional<ShaderStage> StageFromName(const fs::path& source);
		[[nodiscard]] static std::vector<std::wstring> BuildArgs(const ShaderCompileRequest& request, ShaderStage stage);
		[[nodiscard]] std::string GetVersion() const;

		[[nodiscard]] Result<CompiledShader> Compile(const ShaderCompileRequest& request);

	private:
		struct Dxc;
		std::unique_ptr<Dxc> m_dxc;
	};
}
