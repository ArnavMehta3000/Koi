#include "Koi/Tools/ShaderCompiler/ShaderBuild.h"
#include "Koi/Tools/ShaderCompiler/ShaderCompiler.h"
#include "Koi/Engine/Core/Hash.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/Text/StringUtils.h"
#include <cctype>
#include <fstream>
#include <future>
#include <iterator>
#include <mutex>
#include <ranges>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace koi
{
	namespace
	{
		using namespace std::string_literals;

		constexpr std::string_view kReflectionExt = ".refl.toml";

		struct Variant
		{
			std::string              Source;  // virtual, no extension
			std::string              Name;
			std::vector<std::string> Combo;   // the permutation defines, which key the manifest record
			ShaderCompileRequest     Request;
			std::string              Base;    // output path under OutDir, no extension
			std::string              ArgsHash;

			std::string              Hash;
			std::vector<std::string> Dependencies;  // virtual: the source, then its includes
		};

		// What the last build recorded for a variant
		struct Record
		{
			std::string              ArgsHash;
			std::string              Hash;
			std::vector<std::string> Dependencies;
		};

		class Mounts
		{
		public:
			explicit Mounts(const ShaderBuildDesc& desc)
				: m_list{ { desc.Scheme, desc.Root.lexically_normal() }, { "engine"s, desc.EngineDir.lexically_normal() } }
			{
			}

			[[nodiscard]] std::string ToVirtual(const fs::path& file) const
			{
				for (const auto& [scheme, root] : m_list)
				{
					const fs::path relative = file.lexically_normal().lexically_relative(root);
					if (!relative.empty() && *relative.begin() != "..")
						return scheme + "://" + relative.generic_string();
				}
				return file.generic_string();
			}

			[[nodiscard]] fs::path ToDisk(std::string_view path) const
			{
				for (const auto& [scheme, root] : m_list)
				{
					const std::string prefix = scheme + "://";
					if (path.starts_with(prefix))
						return root / path.substr(prefix.size());
				}
				return fs::path(path);
			}

		private:
			std::vector<std::pair<std::string, fs::path>> m_list;
		};

		Result<std::string> DefineValue(const toml::node& node)
		{
			if (const auto value = node.value_exact<bool>())        return *value ? "1"s : "0"s;
			if (const auto value = node.value_exact<i64>())         return std::to_string(*value);
			if (const auto value = node.value_exact<f64>())         return std::format("{}", *value);
			if (const auto value = node.value_exact<std::string>()) return *value;
			return Error::Make("a permutation value must be a bool, number or string");
		}

		std::string Join(const std::vector<std::string>& parts, std::string_view separator)
		{
			std::string joined;
			for (const std::string& part : parts)
			{
				if (!joined.empty()) joined += separator;
				joined += part;
			}
			return joined;
		}

		std::string HashArgs(const ShaderCompileRequest& request, ShaderStage stage, std::string_view version)
		{
			u64 hash = utils::kFnvOffset;
			utils::FnvFeed(hash, version);
			for (const std::wstring& arg : ShaderCompiler::BuildArgs(request, stage))
			{
				utils::FnvFeed(hash, "\n");
				utils::FnvFeed(hash, utils::FromWide(arg));
			}
			for (const fs::path& dir : request.IncludeDirs)
			{
				utils::FnvFeed(hash, "\n-I");
				utils::FnvFeed(hash, dir.generic_string());
			}
			return std::format("{:016x}", hash);
		}

		Result<std::vector<Variant>> Expand(const ShaderBuildDesc& desc, const toml::table& root, std::string_view version)
		{
			const std::string file   = desc.ShadersToml.filename().string();
			const fs::path shaderDir = desc.ShadersToml.parent_path();

			const toml::array* list = root["shaders"].as_array();
			if (!list)
				return Error::Make("{} has no `shaders = [...]` list", file);

			std::vector<fs::path> includeDirs{ desc.Root };
			if (desc.EngineDir.lexically_normal() != desc.Root.lexically_normal())
				includeDirs.push_back(desc.EngineDir);

			std::vector<Variant> variants;
			for (const toml::node& node : *list)
			{
				const toml::table* entry = node.as_table();
				const std::string  name  = entry ? (*entry)["source"].value_or(""s) : node.value_or(""s);
				if (name.empty())
					return Error::Make("{}: every shader is a file name or a table with a `source`", file);

				const fs::path src = (shaderDir / name).lexically_normal();
				if (!fs::exists(src))
					return Error::Make("{} lists {}, but there's no such file", file, name);
				if (!ShaderCompiler::StageFromName(src))
					return Error::Make("{}: can't tell what stage {} is. End its name in VS, PS, CS, HS, DS or GS", file, name);

				std::vector<std::string> defines;
				if (const toml::array* defineList = entry ? (*entry)["defines"].as_array() : nullptr)
				{
					for (const toml::node& define : *defineList)
					{
						defines.push_back(define.value_or(""s));
					}
				}

				// One combo per mix of permutation values. toml::table iterates in key order, so names never shuffle
				std::vector<std::vector<std::string>> combos{ {} };
				if (const toml::table* permutations = entry ? (*entry)["permutations"].as_table() : nullptr)
				{
					for (const auto& [key, values] : *permutations)
					{
						const toml::array* options = values.as_array();
						if (!options || options->empty())
							return Error::Make("{}: {} permutation {} needs a list of values", file, name, key.str());

						std::vector<std::vector<std::string>> grown;
						for (const std::vector<std::string>& combo : combos)
						{
							for (const toml::node& option : *options)
							{
								Result<std::string> value = DefineValue(option);
								if (!value)
									return Error::Make("{}: {} permutation {}: {}", file, name, key.str(), value.error().Message);

								std::vector<std::string> next = combo;
								next.push_back(std::format("{}={}", key.str(), *value));
								grown.push_back(std::move(next));
							}
						}
						combos = std::move(grown);
					}
				}

				const std::string relative = src.lexically_relative(desc.Root).generic_string();
				const std::string virtualPath = desc.Scheme + "://" + fs::path(relative).replace_extension().generic_string();

				std::string folder = src.parent_path().lexically_relative(shaderDir).generic_string();
				if (folder == ".") folder.clear();

				for (std::vector<std::string>& combo : combos)
				{
					std::string suffix = combo.empty() ? "" : "_" + Join(combo, "_");
					std::ranges::replace_if(suffix, [](char c) { return !std::isalnum(static_cast<unsigned char>(c)); }, '_');

					Variant variant
					{
						.Source = virtualPath,
						.Name   = combo.empty() ? relative : std::format("{} [{}]", relative, Join(combo, " ")),
						.Base   = (folder.empty() ? "" : folder + "/") + src.stem().string() + suffix,
					};
					variant.Request.Source      = src;
					variant.Request.IncludeDirs = includeDirs;
					variant.Request.Defines     = defines;
					variant.Request.Defines.insert(variant.Request.Defines.end(), combo.begin(), combo.end());
					variant.ArgsHash            = HashArgs(variant.Request, *ShaderCompiler::StageFromName(src), version);
					variant.Combo               = std::move(combo);
					variants.push_back(std::move(variant));
				}
			}
			return variants;
		}

		std::unordered_map<std::string, Record> LoadRecords(const fs::path& manifest)
		{
			std::unordered_map<std::string, Record> records;
			if (!fs::exists(manifest)) return records;

			toml::table root;
			try
			{
				root = toml::parse_file(manifest.string());
			}
			catch (const toml::parse_error&)
			{
				return records;  // rebuilds everything
			}

			if (const toml::array* shaders = root["shader"].as_array())
			{
				for (const toml::node& node : *shaders)
				{
					const toml::table* shader = node.as_table();
					if (!shader) continue;

					Record record
					{
						.ArgsHash = (*shader)["args_hash"].value_or(""s),
						.Hash     = (*shader)["hash"].value_or(""s),
					};
					if (const toml::array* list = (*shader)["dependencies"].as_array())
					{
						for (const toml::node& dependency : *list)
						{
							record.Dependencies.push_back(dependency.value_or(""s));
						}
					}
					records.insert_or_assign((*shader)["cso"].value_or(""s), std::move(record));
				}
			}
			return records;
		}

		bool IsUpToDate(const Variant& variant, const Record* record, const fs::path& outDir, const Mounts& mounts)
		{
			if (!record || record->ArgsHash != variant.ArgsHash) return false;
			if (!fs::exists(outDir / (variant.Base + std::string(kReflectionExt)))) return false;

			std::error_code ec;
			const auto builtAt = fs::last_write_time(outDir / (variant.Base + ".cso"), ec);
			if (ec) return false;

			return std::ranges::all_of(record->Dependencies, [&](const std::string& dependency)
			{
				const auto changedAt = fs::last_write_time(mounts.ToDisk(dependency), ec);
				return !ec && changedAt <= builtAt;
			});
		}

		// Through a temp file, so a reader never sees half a file
		bool WriteFile(const fs::path& path, const void* data, size_t size)
		{
			std::error_code ec;
			fs::create_directories(path.parent_path(), ec);

			fs::path temp = path;
			temp += ".tmp";
			{
				std::ofstream out(temp, std::ios::binary | std::ios::trunc);
				if (!out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size)))
					return false;
			}
			fs::rename(temp, path, ec);
			return !ec;
		}

		bool WriteText(const fs::path& path, std::string_view text)
		{
			return WriteFile(path, text.data(), text.size());
		}

		toml::array ToArray(const std::vector<std::string>& items)
		{
			toml::array array;
			for (const std::string& item : items)
			{
				array.push_back(item);
			}
			return array;
		}

		std::string ToText(const toml::table& table)
		{
			std::ostringstream text;
			text << table << "\n";
			return text.str();
		}

		// Outputs of variants no longer listed would otherwise linger and get cooked
		void RemoveOrphans(const fs::path& outDir, const std::vector<Variant>& variants)
		{
			std::unordered_set<std::string> keep;
			for (const Variant& variant : variants)
			{
				keep.insert(variant.Base);
			}

			std::error_code ec;
			std::vector<fs::path> orphans;
			for (const fs::directory_entry& entry : fs::recursive_directory_iterator(outDir, ec))
			{
				if (!entry.is_regular_file()) continue;

				std::string name = entry.path().lexically_relative(outDir).generic_string();
				if (name.ends_with(kReflectionExt))
				{
					name.resize(name.size() - kReflectionExt.size());
				}
				else
				{
					const std::string ext = entry.path().extension().string();
					if (ext == ".refl" || ext == ".tmp")
					{
						orphans.push_back(entry.path());
						continue;
					}
					if (ext != ".cso" && ext != ".pdb") continue;
					name.resize(name.size() - ext.size());
				}

				if (!keep.contains(name))
					orphans.push_back(entry.path());
			}

			for (const fs::path& orphan : orphans)
				fs::remove(orphan, ec);
		}
	}

	Result<ShaderBuildReport> ShaderBuild::Run(const ShaderBuildDesc& desc, const ProgressFn& onCompile)
	{
		ZoneScoped;

		toml::table root;
		try
		{
			root = toml::parse_file(desc.ShadersToml.string());
		}
		catch (const toml::parse_error& e)
		{
			return Error::Make("Couldn't parse {}: {}", desc.ShadersToml.string(), e.description());
		}

		ShaderCompiler first;
		const std::string version = first.GetVersion();

		Result<std::vector<Variant>> expanded = Expand(desc, root, version);
		if (!expanded)
			return std::unexpected(expanded.error());
		std::vector<Variant>& variants = *expanded;

		const Mounts mounts(desc);
		const fs::path manifestPath = desc.OutDir / "Manifest.toml";
		const auto records = LoadRecords(manifestPath);

		std::vector<Variant*> jobs;
		for (Variant& variant : variants)
		{
			const auto it = records.find(variant.Base + ".cso");
			const Record* record = it != records.end() ? &it->second : nullptr;

			if (!desc.Force && IsUpToDate(variant, record, desc.OutDir, mounts))
			{
				variant.Hash         = record->Hash;
				variant.Dependencies = record->Dependencies;
			}
			else
			{
				jobs.push_back(&variant);
			}
		}

		ShaderBuildReport report{ .Variants = static_cast<u32>(variants.size()) };
		std::mutex mutex;
		std::atomic<size_t> next = 0;

		auto work = [&](ShaderCompiler& compiler)
		{
			for (size_t i = next++; i < jobs.size(); i = next++)
			{
				Variant& variant = *jobs[i];
				if (onCompile)
				{
					std::scoped_lock lock(mutex);
					onCompile(variant.Name);
				}

				const fs::path cso = desc.OutDir / (variant.Base + ".cso");
				variant.Dependencies = { mounts.ToVirtual(variant.Request.Source) };

				Result<CompiledShader> shader = compiler.Compile(variant.Request);
				if (shader)
				{
					for (const fs::path& include : shader->Includes)
						variant.Dependencies.push_back(mounts.ToVirtual(include));
					variant.Hash = shader->Reflection.Hash;

					toml::table reflection = shader->Reflection.ToToml();
					reflection.insert("source", variant.Source);

					const bool written = WriteFile(cso, shader->Bytecode.data(), shader->Bytecode.size())
						&& WriteText(desc.OutDir / (variant.Base + std::string(kReflectionExt)), ToText(reflection));

					std::scoped_lock lock(mutex);
					if (written)
						report.Compiled.push_back(variant.Name);
					else
						report.Failures.push_back({ variant.Name, std::format("Couldn't write {}", cso.string()) });
					continue;
				}

				// No .cso, so the next build tries again even if nothing changes
				std::error_code ec;
				fs::remove(cso, ec);

				std::scoped_lock lock(mutex);
				report.Failures.push_back({ variant.Name, shader.error().Message });
			}
		};

		if (!jobs.empty())
		{
			const u32 workers = std::min<u32>(desc.Jobs ? desc.Jobs : std::max(1u, std::thread::hardware_concurrency()), static_cast<u32>(jobs.size()));

			std::vector<std::future<void>> others;
			for (u32 i = 1; i < workers; ++i)
			{
				others.push_back(std::async(std::launch::async, [&] { ShaderCompiler compiler; work(compiler); }));
			}
			work(first);
			for (std::future<void>& other : others)
				other.get();
		}

		toml::array shaders;
		for (const Variant& variant : variants)
		{
			shaders.push_back(toml::table
			{
				{ "source",       variant.Source },
				{ "defines",      ToArray(variant.Combo) },
				{ "cso",          variant.Base + ".cso" },
				{ "reflection",   variant.Base + std::string(kReflectionExt) },
				{ "hash",         variant.Hash },
				{ "args_hash",    variant.ArgsHash },
				{ "dependencies", ToArray(variant.Dependeencies) },
			});
		}

		const std::string text = std::format("# Written by ksc from {}, so edits here get overwritten\n\n{}",
			desc.ShadersToml.filename().string(), ToText(toml::table{ { "shader", std::move(shaders) } }));

		// Only touched when something changed
		bool same = false;
		if (std::ifstream in(manifestPath, std::ios::binary); in)
		{
			const std::string old((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
			same = old == text;
		}
		if (!same && !WriteText(manifestPath, text))
			return Error::Make("Couldn't write {}", manifestPath.string());

		RemoveOrphans(desc.OutDir, variants);

		std::ranges::sort(report.Compiled);
		std::ranges::sort(report.Failures, {}, &ShaderBuildReport::Failure::Name);
		return report;
	}
}
