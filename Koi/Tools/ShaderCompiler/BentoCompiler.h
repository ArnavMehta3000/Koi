#pragma once
#include "Koi/Engine/Core/Error.h"
#include "Koi/Engine/Core/Types.h"
#include "Koi/Tools/ShaderCompiler/ShaderReflection.h"
#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace koi
{
	namespace fs = std::filesystem;

	struct BentoEntry
	{
		std::string        Name;
		ShaderStage        Stage = ShaderStage::Vertex;
		std::array<u32, 3> NumThreads{};
		std::vector<byte>  Bytecode;
	};

	struct BentoOutput
	{
		std::vector<BentoEntry> Entries;       // empty for a file that only gets imported
		std::vector<fs::path>   Dependencies;  // the source, then its imports. Filled on failure too
		std::string             Messages;      // errors and warnings
		bool                    Succeeded = false;
	};

	class BentoCompiler
	{
	public:
		[[nodiscard]] static BentoOutput Compile(const fs::path& source, const std::vector<fs::path>& importDirs);
	};
}
