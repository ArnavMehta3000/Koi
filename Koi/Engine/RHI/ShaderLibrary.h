#pragma once
#include "Koi/Engine/Core/Config.h"
#include "Koi/Engine/RHI/Types.h"
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace koi
{
	namespace fs = std::filesystem;

	// Every Bento shader, named by file and entry point: "engine://Content/Shaders/Blit.bento:ps_main".
	class ShaderLibrary : public NonCopyable
	{
	public:
		[[nodiscard]] static bool IsBento(std::string_view path) { return path.contains(".bento:"); }

		[[nodiscard]] std::span<const byte> GetShader(std::string_view path);
		[[nodiscard]] ShaderInfo GetInfo(std::string_view path);
		[[nodiscard]] bool IsBuilt(std::string_view path);

#if KOI_WITH_EDITOR
		struct RebuildResult
		{
			std::vector<std::string> Changed;  // entry point paths
			u32                      Failed = 0;
		};

		RebuildResult Rebuild(bool force);
		[[nodiscard]] bool Cook(std::string_view scheme, const fs::path& outDir);
#endif

	private:
		struct Shader
		{
			std::vector<byte> Bytecode;
			ShaderInfo        Info;
		};

		void Load();
		[[nodiscard]] const Shader* Find(std::string_view path);

	private:
		std::map<std::string, Shader, std::less<>> m_shaders;
		bool                                       m_loaded = false;

#if KOI_WITH_EDITOR
		struct Source
		{
			std::map<fs::path, fs::file_time_type> Dependencies;  // when each was last written, as of the last compile
			bool                                   Failed = false;
		};
		std::map<std::string, Source, std::less<>> m_sources;  // by virtual path
#endif
	};
}
