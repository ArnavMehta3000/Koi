#include "Koi/Engine/RHI/ShaderLibrary.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/IO/VirtualFileSystem.h"
#include "Koi/Engine/Logging/Logger.h"
#include <algorithm>
#include <format>
#include <toml++/toml.hpp>

#if KOI_WITH_EDITOR
#include "Koi/Tools/ShaderCompiler/BentoCompiler.h"
#include <chrono>
#include <exception>
#include <fstream>
#include <unordered_map>
#endif

namespace koi
{
	namespace
	{
		constexpr std::string_view kManifest = "Bento.toml";

#if KOI_WITH_EDITOR
		fs::file_time_type WrittenAt(const fs::path& path)
		{
			std::error_code ec;
			const fs::file_time_type time = fs::last_write_time(path, ec);
			return ec ? fs::file_time_type::min() : time;
		}

		bool WriteFile(const fs::path& path, std::span<const byte> bytes)
		{
			std::error_code ec;
			fs::create_directories(path.parent_path(), ec);
			std::ofstream out(path, std::ios::binary | std::ios::trunc);
			return static_cast<bool>(out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())));
		}
#endif
	}

	std::span<const byte> ShaderLibrary::GetShader(std::string_view path)
	{
		const Shader* shader = Find(path);
		return shader ? std::span<const byte>(shader->Bytecode) : std::span<const byte>();
	}

	ShaderInfo ShaderLibrary::GetInfo(std::string_view path)
	{
		const Shader* shader = Find(path);
		return shader ? shader->Info : ShaderInfo();
	}

	bool ShaderLibrary::IsBuilt(std::string_view path)
	{
		Load();
		return m_shaders.contains(path);
	}

	const ShaderLibrary::Shader* ShaderLibrary::Find(std::string_view path)
	{
		Load();
		if (const auto it = m_shaders.find(path); it != m_shaders.end())
		{
			return &it->second;
		}

		KOI_LOG(Shaders, Error, "{} isn't built - it failed to compile, or there's no such file or entry point", path);
		return nullptr;
	}

#if KOI_WITH_EDITOR
	void ShaderLibrary::Load()
	{
		if (!m_loaded)
		{
			std::ignore = Rebuild(false);
		}
	}

	ShaderLibrary::RebuildResult ShaderLibrary::Rebuild(bool force)
	{
		ZoneScoped;
		m_loaded = true;

		// The first root of a scheme is its source tree
		std::unordered_map<std::string, fs::path> roots;
		VirtualFileSystem::Get().ForEachDiskRoot([&](std::string_view scheme, const fs::path& root)
		{
			roots.try_emplace(std::string(scheme), root);
		});

		const auto start = std::chrono::steady_clock::now();
		const std::vector<fs::path> importDirs{ roots["engine"] / "Content" / "Shaders" };

		RebuildResult result;
		std::map<std::string, Source, std::less<>> sources;
		u32 compiled = 0;
		for (const std::string scheme : { "engine", "project" })
		{
			const fs::path& root = roots[scheme];
			std::error_code ec;
			for (const fs::directory_entry& file : fs::recursive_directory_iterator(root / "Content" / "Shaders", ec))
			{
				if (!file.is_regular_file() || file.path().extension() != ".bento") continue;

				const std::string name = std::format("{}://{}", scheme, file.path().lexically_relative(root).generic_string());
				Source& source = sources[name];
				if (const auto old = m_sources.find(name); old != m_sources.end())
				{
					source = old->second;
					const bool current = std::ranges::all_of(source.Dependencies,
						[](const auto& dependency) { return WrittenAt(dependency.first) == dependency.second; });

					if (current && !source.Failed && !force)
						continue;
				}

				BentoOutput output;
				try
				{
					output = BentoCompiler::Compile(file.path(), importDirs);
				}
				catch (const std::exception& e)
				{
					output = { .Messages = e.what() };
				}

				++compiled;
				source = { .Failed = !output.Succeeded };
				for (const fs::path& dependency : output.Dependencies)
				{
					source.Dependencies.emplace(dependency, WrittenAt(dependency));
				}

				if (!output.Succeeded)
				{
					KOI_LOG(Shaders, Error, "{} didn't compile:\n{}", name, output.Messages);
					++result.Failed;
					continue;
				}
				if (!output.Messages.empty())
				{
					KOI_LOG(Shaders, Warn, "{}:\n{}", name, output.Messages);
				}

				std::erase_if(m_shaders, [&](const auto& shader) { return shader.first.starts_with(name + ":"); });
				for (BentoEntry& entry : output.Entries)
				{
					std::string path = std::format("{}:{}", name, entry.Name);
					m_shaders.insert_or_assign(path, Shader{ .Bytecode = std::move(entry.Bytecode), .Info = { .ThreadGroup = entry.NumThreads } });
					result.Changed.push_back(std::move(path));
				}
			}
		}

		std::erase_if(m_shaders, [&](const auto& shader) { return !sources.contains(shader.first.substr(0, shader.first.rfind(':'))); });
		m_sources = std::move(sources);

		if (compiled)
		{
			const f64 ms = std::chrono::duration<f64, std::milli>(std::chrono::steady_clock::now() - start).count();
			KOI_LOG(Shaders, Info, "{} Bento file(s) compiled into {} entry point(s), {} failed in {:.1f} ms", compiled, result.Changed.size(), result.Failed, ms);
		}
		return result;
	}

	bool ShaderLibrary::Cook(std::string_view scheme, const fs::path& outDir)
	{
		Load();

		toml::array list;
		const std::string prefix = std::string(scheme) + "://Content/Shaders/";
		for (const auto& [path, shader] : m_shaders)
		{
			if (!path.starts_with(prefix)) continue;

			// blit.bento:ps_main -> blit.ps_main.dxil
			std::string file = path.substr(prefix.size());
			file.replace(file.rfind(".bento:"), 7, ".");
			file += ".dxil";
			if (!WriteFile(outDir / file, shader.Bytecode)) return false;

			const auto& threads = shader.Info.ThreadGroup;
			list.push_back(toml::table
			{
				{ "path",       path },
				{ "file",       file },
				{ "numthreads", toml::array{ i64(threads[0]), i64(threads[1]), i64(threads[2]) } },
			});
		}
		if (list.empty()) return true;

		std::ofstream out(outDir / kManifest, std::ios::binary | std::ios::trunc);
		out << toml::table{ { "shader", std::move(list) } } << "\n";
		return static_cast<bool>(out);
	}
#else
	void ShaderLibrary::Load()
	{
		if (std::exchange(m_loaded, true)) return;
		ZoneScoped;

		for (const std::string_view scheme : { "engine", "project" })
		{
			const std::string folder = std::string(scheme) + "://Shaders/";
			const Result<std::vector<byte>> manifest = VirtualFileSystem::Get().Read(folder + std::string(kManifest));
			if (!manifest) continue;  // no Bento shaders in this one

			toml::table root;
			try
			{
				root = toml::parse(std::string_view(reinterpret_cast<const char*>(manifest->data()), manifest->size()));
			}
			catch (const toml::parse_error& e)
			{
				KOI_LOG(Shaders, Error, "Couldn't make sense of {}{}: {}", folder, kManifest, e.description());
				continue;
			}

			const toml::array* list = root["shader"].as_array();
			for (size_t i = 0; list && i < list->size(); ++i)
			{
				const toml::node_view<const toml::node> entry((*list)[i]);
				const std::string file = entry["file"].value_or(std::string());
				Result<std::vector<byte>> bytecode = VirtualFileSystem::Get().Read(folder + file);
				if (!bytecode)
				{
					KOI_LOG(Shaders, Error, "Couldn't read {}{}: {}", folder, file, bytecode.error().Message);
					continue;
				}

				Shader shader{ .Bytecode = std::move(*bytecode) };
				for (size_t axis = 0; axis < 3; ++axis)
				{
					shader.Info.ThreadGroup[axis] = entry["numthreads"][axis].value_or(0u);
				}
				m_shaders.insert_or_assign(entry["path"].value_or(std::string()), std::move(shader));
			}
		}
	}
#endif
}
