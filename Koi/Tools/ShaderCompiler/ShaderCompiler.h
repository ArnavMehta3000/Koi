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

	struct ShaderCompileRequest
	{
		fs::path                 Source;
		std::vector<std::string> Defines;      // "NAME=VALUE"
		std::vector<fs::path>    IncludeDirs;  // searched after the including file's folder
	};

	struct CompiledShader
	{
		std::vector<byte>     Bytecode;
		ShaderReflection      Reflection;
		std::vector<fs::path> Includes;  // every file pulled in through #include, each once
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
