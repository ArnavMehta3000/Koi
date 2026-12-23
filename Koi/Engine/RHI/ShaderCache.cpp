#include "Koi/Engine/RHI/ShaderCache.h"
#include "Koi/Engine/Core/Hash.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/IO/VirtualFileSystem.h"
#include "Koi/Engine/Logging/Logger.h"
#include <algorithm>
#include <format>
#include <toml++/toml.hpp>

#if KOI_WITH_EDITOR
#include "Koi/Tools/ShaderCompiler/ShaderBuild.h"
#include <chrono>
#include <exception>
#endif

namespace koi
{
	namespace
	{
		bool ReadInfo(const std::string& virtualPath, ShaderInfo& outInfo)
		{
			const Result<std::vector<byte>> bytes = VirtualFileSystem::Get().Read(virtualPath);
			if (!bytes) return false;

			toml::table root;
			try
			{
				root = toml::parse(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), virtualPath);
			}
			catch (const toml::parse_error&)
			{
				return false;
			}

			if (const toml::array* threads = root["numthreads"].as_array(); threads && threads->size() == 3)
			{
				for (size_t i = 0; i < 3; ++i)
					outInfo.ThreadGroup[i] = static_cast<u32>((*threads)[i].value_or(i64(0)));
			}
			return true;
		}

#if KOI_WITH_EDITOR
		// The editor mounts each source tree with its build output behind it, the same folders xmake builds into
		ShaderCache::RebuildResult RunBuilds(bool force)
		{
			ZoneScoped;

			std::unordered_map<std::string, std::vector<fs::path>> roots;
			VirtualFileSystem::Get().ForEachDiskRoot([&](std::string_view scheme, const fs::path& root)
			{
				roots[std::string(scheme)].push_back(root);
			});

			ShaderCache::RebuildResult result;
			const std::vector<fs::path>& engine = roots["engine"];
			for (const std::string scheme : { "engine", "project" })
			{
				const std::vector<fs::path>& dirs = roots[scheme];
				if (dirs.size() < 2 || engine.empty()) continue;

				const fs::path shadersToml = dirs[0] / "Content" / "Shaders" / "Shaders.toml";
				if (!fs::exists(shadersToml)) continue;

				const auto start = std::chrono::steady_clock::now();
				Result<ShaderBuildReport> report;
				try
				{
					report = ShaderBuild::Run(
					{
						.ShadersToml = shadersToml,
						.Scheme      = scheme,
						.Root        = dirs[0],
						.EngineDir   = engine[0],
						.OutDir      = dirs[1] / "Shaders",
						.Force       = force,
					});
				}
				catch (const std::exception& e)
				{
					report = Error::Make("{}", e.what());
				}

				if (!report)
				{
					KOI_LOG(Shaders, Error, "Couldn't build {}: {}", shadersToml.string(), report.error().Message);
					++result.Failed;
					continue;
				}

				for (const ShaderBuildReport::Failure& failure : report->Failures)
				{
					KOI_LOG(Shaders, Error, "{} didn't compile:\n{}", failure.Name, failure.Message);
				}

				const f64 ms = std::chrono::duration<f64, std::milli>(std::chrono::steady_clock::now() - start).count();
				KOI_LOG(Shaders, Debug, "Built {}://Shaders: {} variant(s), {} shader(s) recompiled, {} failed in {:.1f} ms",
					scheme, report->Variants, report->Compiled.size(), report->Failures.size(), ms);

				result.Failed += static_cast<u32>(report->Failures.size());
				result.Changed.insert(result.Changed.end(), report->Compiled.begin(), report->Compiled.end());
			}
			return result;
		}
#endif
	}

	ShaderDefine ShaderDefine::Parse(std::string_view text)
	{
		const size_t equals = text.find('=');
		return
		{
			.Name  = std::string(text.substr(0, equals)),
			.Value = equals == std::string_view::npos ? std::string() : std::string(text.substr(equals + 1)),
		};
	}

	size_t ShaderKey::Hash::operator()(const ShaderKey& key) const noexcept
	{
		u64 seed = utils::Fnv1a(key.Path);
		utils::HashCombine(seed, static_cast<u64>(key.Type));
		utils::HashCombine(seed, key.DefinesHash);
		return static_cast<size_t>(seed);
	}

	ShaderType ShaderCache::InferType(std::string_view path)
	{
		// Strip directory + (optional) extension to get the stem
		auto slash = path.find_last_of("/\\");
		std::string_view stem = slash == std::string_view::npos ? path : path.substr(slash + 1);
		auto dot = stem.find_last_of('.');
		if (dot != std::string_view::npos) stem = stem.substr(0, dot);

		if (stem.size() < 2) return ShaderType::Unknown;
		std::string_view suffix = stem.substr(stem.size() - 2);
		if (suffix == "VS") return ShaderType::Vertex;
		if (suffix == "PS") return ShaderType::Pixel;
		if (suffix == "CS") return ShaderType::Compute;
		if (suffix == "HS") return ShaderType::Hull;
		if (suffix == "DS") return ShaderType::Domain;
		if (suffix == "GS") return ShaderType::Geometry;
		return ShaderType::Unknown;
	}

	u64 ShaderCache::HashDefines(std::span<const ShaderDefine> defines)
	{
		std::vector<ShaderDefine> sorted(defines.begin(), defines.end());
		std::ranges::sort(sorted, {}, &ShaderDefine::Name);

		u64 hash = utils::kFnvOffset;
		for (const ShaderDefine& define : sorted)
		{
			utils::FnvFeed(hash, define.Name);
			utils::FnvFeed(hash, "=");
			utils::FnvFeed(hash, define.Value);
			utils::FnvFeed(hash, ";");
		}
		return hash;
	}

	std::span<const byte> ShaderCache::GetShader(std::string_view virtualPathNoExt, std::span<const ShaderDefine> defines)
	{
		const Entry* entry = Find(virtualPathNoExt, defines);
		return entry ? std::span<const byte>(entry->Bytecode) : std::span<const byte>();
	}

	ShaderInfo ShaderCache::GetInfo(std::string_view virtualPathNoExt, std::span<const ShaderDefine> defines)
	{
		const Entry* entry = Find(virtualPathNoExt, defines);
		return entry ? entry->Info : ShaderInfo();
	}

	const ShaderCache::Entry* ShaderCache::Find(std::string_view virtualPathNoExt, std::span<const ShaderDefine> defines)
	{
		LoadManifests();

		const ShaderType type = InferType(virtualPathNoExt);
		if (type == ShaderType::Unknown)
		{
			KOI_LOG(Shaders, Error, "ShaderCache: cannot infer type from '{}' (expected *VS/*PS/*CS/*HS/*DS/*GS)", virtualPathNoExt);
			return nullptr;
		}

		const ShaderKey key
		{
			.Path        = std::string(virtualPathNoExt),
			.Type        = type,
			.DefinesHash = HashDefines(defines),
		};

		if (auto it = m_entries.find(key); it != m_entries.end())
		{
			return &it->second;
		}

		const auto built = m_built.find(key);
		if (built == m_built.end())
		{
			const std::string_view scheme = virtualPathNoExt.substr(0, virtualPathNoExt.find("://"));
			if (IsBuilt(virtualPathNoExt))
			{
				std::string wanted;
				for (const ShaderDefine& define : defines)
				{
					wanted += std::format("{}{}={}", wanted.empty() ? "" : " ", define.Name, define.Value);
				}
				KOI_LOG(Shaders, Error, "{} has no permutation [{}]. Check its `permutations` in {}://Content/Shaders/Shaders.toml", virtualPathNoExt, wanted, scheme);
			}
			else
			{
				KOI_LOG(Shaders, Error, "{} isn't built. List it in {}://Content/Shaders/Shaders.toml", virtualPathNoExt, scheme);
			}
			return nullptr;
		}

		Entry entry;
		if (!LoadBuilt(built->second, entry))
			return nullptr;  // failures aren't cached, so a fixed shader loads on the next attempt

		return &m_entries.emplace(key, std::move(entry)).first->second;
	}

	bool ShaderCache::IsCompiled(std::string_view virtualPathNoExt) const
	{
		return std::ranges::any_of(m_entries, [&](const auto& entry)
		{
			return entry.first.Path == virtualPathNoExt;
		});
	}

	bool ShaderCache::IsBuilt(std::string_view virtualPathNoExt)
	{
		LoadManifests();
		return std::ranges::any_of(m_built, [&](const auto& built)
		{
			return built.first.Path == virtualPathNoExt;
		});
	}

#if KOI_WITH_EDITOR
	ShaderCache::RebuildResult ShaderCache::Rebuild(bool force)
	{
		m_builtOnce = true;
		RebuildResult result = RunBuilds(force);

		std::erase_if(m_entries, [&](const auto& entry)
		{
			return std::ranges::contains(result.Changed, entry.first.Path);
		});
		m_built.clear();
		m_manifestsLoaded = false;

		if (result.Failed)
		{
			KOI_LOG(Shaders, Error, "{} shader(s) recompiled, {} failed and kept their last good build", result.Changed.size(), result.Failed);
		}
		else
		{
			KOI_LOG(Shaders, Info, "{} shader(s) recompiled", result.Changed.size());
		}
		return result;
	}
#endif

	void ShaderCache::LoadManifests()
	{
		if (m_manifestsLoaded) return;
		m_manifestsLoaded = true;

		ZoneScoped;

#if KOI_WITH_EDITOR
		// Catches edits made since xmake last built
		if (!std::exchange(m_builtOnce, true))
		{
			std::ignore = RunBuilds(false);
		}
#endif

		for (const std::string_view scheme : { "engine", "project" })
		{
			const std::string manifestPath = std::string(scheme) + "://Shaders/Manifest.toml";
			const Result<std::vector<byte>> bytes = VirtualFileSystem::Get().Read(manifestPath);
			if (!bytes)
			{
				// Projects without a Shaders.toml simply have nothing here
				if (scheme == "engine")
				{
					KOI_LOG(Shaders, Error, "No engine shaders built ({} is missing)", manifestPath);
				}
				continue;
			}

			toml::table root;
			try
			{
				root = toml::parse(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), manifestPath);
			}
			catch (const toml::parse_error& e)
			{
				KOI_LOG(Shaders, Error, "Couldn't make sense of {}: {}", manifestPath, e.description());
				continue;
			}

			const toml::array* shaders = root["shader"].as_array();
			if (!shaders) continue;

			size_t count = 0;
			for (const toml::node& node : *shaders)
			{
				const toml::table* shader = node.as_table();
				if (!shader) continue;

				const std::string source = (*shader)["source"].value_or(std::string());
				const std::string cso    = (*shader)["cso"].value_or(std::string());
				if (source.empty() || cso.empty()) continue;

				std::vector<ShaderDefine> defines;
				if (const toml::array* list = (*shader)["defines"].as_array())
				{
					for (const toml::node& define : *list)
					{
						defines.push_back(ShaderDefine::Parse(define.value_or(std::string_view())));
					}
				}

				BuiltShader built{ .Bytecode = std::string(scheme) + "://Shaders/" + cso };
				if (const std::string refl = (*shader)["reflection"].value_or(std::string()); !refl.empty())
				{
					built.Reflection = std::string(scheme) + "://Shaders/" + refl;
				}

				const ShaderKey key
				{
					.Path        = source,
					.Type        = InferType(source),
					.DefinesHash = HashDefines(defines),
				};
				m_built.insert_or_assign(key, std::move(built));
				++count;
			}

			KOI_LOG(Shaders, Debug, "Found {} built shader variant(s) for {}://", count, scheme);
		}
	}

	bool ShaderCache::LoadBuilt(const BuiltShader& built, Entry& outEntry)
	{
		ZoneScoped;

		Result<std::vector<byte>> data = VirtualFileSystem::Get().Read(built.Bytecode);
		if (!data)
		{
			KOI_LOG(Shaders, Error, "Couldn't read {} ({}). It didn't compile, or the build is incomplete", built.Bytecode, data.error().Message);
			return false;
		}

		outEntry.Bytecode = std::move(*data);

		if (!ReadInfo(built.Reflection, outEntry.Info))
		{
			KOI_LOG(Shaders, Warn, "Couldn't read {}, so {} has no reflection data", built.Reflection, built.Bytecode);
		}

		KOI_LOG(Shaders, Trace, "Loaded shader {} ({} bytes)", built.Bytecode, outEntry.Bytecode.size());
		return true;
	}
}
