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
			std::string              Pdb;           // under OutDir, empty without one
			std::vector<std::string> Dependencies;  // virtual: the source, then its includes
		};

		// What the last build recorded for a variant
		struct Record
		{
			std::string              ArgsHash;
			std::string              Hash;
			std::string              Pdb;
			std::vector<std::string> Dependencies;
		};

		// One permutation value of a variant, e.g. TAPS = "9"
		using Combo = std::vector<std::pair<std::string, std::string>>;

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

		// Reads optimize / debug / args from a file, shader or variant table on top of what's already set
		Result<void> ApplySettings(const toml::table& table, ShaderSettings& settings, std::string_view where, std::initializer_list<std::string_view> otherKeys)
		{
			for (const auto& [key, value] : table)
			{
				const std::string_view name = key.str();
				if (name != "optimize" && name != "debug" && name != "args" && std::ranges::find(otherKeys, name) == otherKeys.end())
					return Error::Make("{}: unknown key `{}`", where, name);
			}

			if (const toml::node* node = table.get("optimize"))
			{
				const std::optional<i64> level = node->value_exact<i64>();
				if (!level || *level < 0 || *level > 3)
					return Error::Make("{}: `optimize` is 0 (off) to 3", where);
				settings.Optimize = static_cast<u8>(*level);
			}

			if (const toml::node* node = table.get("debug"))
			{
				const std::string mode = node->value_or(""s);
				if      (mode == "none")  settings.Debug = ShaderDebugInfo::None;
				else if (mode == "embed") settings.Debug = ShaderDebugInfo::Embed;
				else if (mode == "pdb")   settings.Debug = ShaderDebugInfo::Pdb;
				else return Error::Make("{}: `debug` is \"none\", \"embed\" or \"pdb\"", where);
			}

			if (const toml::node* node = table.get("args"))
			{
				const toml::array* args = node->as_array();
				if (!args)
					return Error::Make("{}: `args` is a list of strings", where);

				for (const toml::node& arg : *args)
				{
					const std::optional<std::string> text = arg.value_exact<std::string>();
					if (!text)
						return Error::Make("{}: `args` is a list of strings", where);
					settings.Args.push_back(*text);
				}
			}
			return {};
		}

		// Whether every `when` value matches this variant's permutation values
		Result<bool> Matches(const toml::table& when, const Combo& combo, std::string_view where)
		{
			for (const auto& [key, value] : when)
			{
				const auto it = std::ranges::find(combo, key.str(), &Combo::value_type::first);
				if (it == combo.end())
					return Error::Make("{}: `when` names {}, which isn't one of its permutations", where, key.str());

				Result<std::string> wanted = DefineValue(value);
				if (!wanted)
					return Error::Make("{}: {}", where, wanted.error().Message);
				if (*wanted != it->second)
					return false;
			}
			return true;
		}

		Result<std::vector<Variant>> Expand(const ShaderBuildDesc& desc, const toml::table& root, std::string_view version)
		{
			const std::string file   = desc.ShadersToml.filename().string();
			const fs::path shaderDir = desc.ShadersToml.parent_path();

			const toml::array* list = root["shaders"].as_array();
			if (!list)
				return Error::Make("{} has no `shaders = [...]` list", file);

			ShaderSettings fileSettings = ShaderSettings::ForMode();
			if (Result<void> applied = ApplySettings(root, fileSettings, file, { "shaders" }); !applied)
				return std::unexpected(applied.error());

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

				const std::string where = std::format("{}: {}", file, name);
				const fs::path src = (shaderDir / name).lexically_normal();
				if (!fs::exists(src))
					return Error::Make("{} lists {}, but there's no such file", file, name);
				if (!ShaderCompiler::StageFromName(src))
					return Error::Make("{}: can't tell the stage. End its name in VS, PS, CS, HS, DS or GS", where);

				ShaderSettings shaderSettings = fileSettings;
				if (entry)
				{
					if (Result<void> applied = ApplySettings(*entry, shaderSettings, where, { "source", "defines", "permutations", "variants" }); !applied)
						return std::unexpected(applied.error());
				}

				std::vector<std::string> defines;
				if (const toml::array* defineList = entry ? (*entry)["defines"].as_array() : nullptr)
				{
					for (const toml::node& define : *defineList)
					{
						defines.push_back(define.value_or(""s));
					}
				}

				// One combo per mix of permutation values. toml::table iterates in key order, so names never shuffle
				std::vector<Combo> combos{ {} };
				if (const toml::table* permutations = entry ? (*entry)["permutations"].as_table() : nullptr)
				{
					for (const auto& [key, values] : *permutations)
					{
						const toml::array* options = values.as_array();
						if (!options || options->empty())
							return Error::Make("{}: permutation {} needs a list of values", where, key.str());

						std::vector<Combo> grown;
						for (const Combo& combo : combos)
						{
							for (const toml::node& option : *options)
							{
								Result<std::string> value = DefineValue(option);
								if (!value)
									return Error::Make("{}: permutation {}: {}", where, key.str(), value.error().Message);

								Combo next = combo;
								next.emplace_back(std::string(key.str()), std::move(*value));
								grown.push_back(std::move(next));
							}
						}
						combos = std::move(grown);
					}
				}

				const toml::array* overrides = entry ? (*entry)["variants"].as_array() : nullptr;

				const std::string relative = src.lexically_relative(desc.Root).generic_string();
				const std::string virtualPath = desc.Scheme + "://" + fs::path(relative).replace_extension().generic_string();

				std::string folder = src.parent_path().lexically_relative(shaderDir).generic_string();
				if (folder == ".") folder.clear();

				for (const Combo& combo : combos)
				{
					std::vector<std::string> comboDefines;
					for (const auto& [key, value] : combo)
					{
						comboDefines.push_back(std::format("{}={}", key, value));
					}

					ShaderSettings settings = shaderSettings;
					for (size_t i = 0; overrides && i < overrides->size(); ++i)
					{
						const std::string at = std::format("{} variants[{}]", where, i);
						const toml::table* variantTable = (*overrides)[i].as_table();
						const toml::table* when         = variantTable ? (*variantTable)["when"].as_table() : nullptr;
						if (!when)
							return Error::Make("{}: needs a `when = {{ ... }}` table", at);

						Result<bool> matches = Matches(*when, combo, at);
						if (!matches)
							return std::unexpected(matches.error());
						if (!*matches)
							continue;

						if (Result<void> applied = ApplySettings(*variantTable, settings, at, { "when" }); !applied)
							return std::unexpected(applied.error());
					}

					std::string suffix = comboDefines.empty() ? "" : "_" + Join(comboDefines, "_");
					std::ranges::replace_if(suffix, [](char c) { return !std::isalnum(static_cast<unsigned char>(c)); }, '_');

					Variant variant
					{
						.Source = virtualPath,
						.Name   = comboDefines.empty() ? relative : std::format("{} [{}]", relative, Join(comboDefines, " ")),
						.Base   = (folder.empty() ? "" : folder + "/") + src.stem().string() + suffix,
					};
					variant.Request.Source      = src;
					variant.Request.IncludeDirs = includeDirs;
					variant.Request.Defines     = defines;
					variant.Request.Defines.insert(variant.Request.Defines.end(), comboDefines.begin(), comboDefines.end());
					variant.Request.Settings    = std::move(settings);
					variant.Request.PdbDir      = desc.OutDir / "PDB";
					variant.ArgsHash            = HashArgs(variant.Request, *ShaderCompiler::StageFromName(src), version);
					variant.Combo               = std::move(comboDefines);
					variants.push_back(std::move(variant));
				}
			}
			return variants;
		}

		std::unordered_map<std::string, Record> LoadRecords(const fs::path& state)
		{
			std::unordered_map<std::string, Record> records;
			if (!fs::exists(state)) return records;

			toml::table root;
			try
			{
				root = toml::parse_file(state.string());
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
						.Pdb      = (*shader)["pdb"].value_or(""s),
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
			if (!record->Pdb.empty() && !fs::exists(outDir / record->Pdb)) return false;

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

		bool WriteIfChanged(const fs::path& path, std::string_view text)
		{
			if (std::ifstream in(path, std::ios::binary); in)
			{
				const std::string old((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
				if (old == text) return true;
			}
			return WriteText(path, text);
		}

		// Outputs of variants no longer listed, or of old compiles, would otherwise linger and get cooked
		void RemoveOrphans(const fs::path& outDir, const std::vector<Variant>& variants)
		{
			std::unordered_set<std::string> keep;
			for (const Variant& variant : variants)
			{
				keep.insert(variant.Base + ".cso");
				keep.insert(variant.Base + std::string(kReflectionExt));
				if (!variant.Pdb.empty())
					keep.insert(variant.Pdb);
			}

			std::error_code ec;
			std::vector<fs::path> orphans;
			for (const fs::directory_entry& entry : fs::recursive_directory_iterator(outDir, ec))
			{
				if (!entry.is_regular_file()) continue;

				const std::string name = entry.path().lexically_relative(outDir).generic_string();
				const std::string ext  = entry.path().extension().string();
				const bool output = ext == ".cso" || ext == ".pdb" || ext == ".refl" || ext == ".tmp" || name.ends_with(kReflectionExt);
				if (output && !keep.contains(name))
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
		const fs::path statePath    = desc.OutDir / "Build.toml";
		const auto records = LoadRecords(statePath);

		std::vector<Variant*> jobs;
		for (Variant& variant : variants)
		{
			const auto it = records.find(variant.Base + ".cso");
			const Record* record = it != records.end() ? &it->second : nullptr;

			if (!desc.Force && IsUpToDate(variant, record, desc.OutDir, mounts))
			{
				variant.Hash         = record->Hash;
				variant.Pdb          = record->Pdb;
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

					variant.Pdb = shader->PdbName.empty() ? "" : "PDB/" + shader->PdbName;

					const bool written = WriteFile(cso, shader->Bytecode.data(), shader->Bytecode.size())
						&& WriteText(desc.OutDir / (variant.Base + std::string(kReflectionExt)), ToText(reflection))
						&& (variant.Pdb.empty() || WriteFile(desc.OutDir / variant.Pdb, shader->Pdb.data(), shader->Pdb.size()));

					std::scoped_lock lock(mutex);
					if (written)
						report.Compiled.push_back(variant.Source);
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

		toml::array shaders, state;
		for (const Variant& variant : variants)
		{
			toml::table shader
			{
				{ "source",     variant.Source },
				{ "defines",    ToArray(variant.Combo) },
				{ "cso",        variant.Base + ".cso" },
				{ "reflection", variant.Base + std::string(kReflectionExt) },
				{ "hash",       variant.Hash },
			};
			toml::table record
			{
				{ "cso",          variant.Base + ".cso" },
				{ "hash",         variant.Hash },
				{ "args_hash",    variant.ArgsHash },
				{ "dependencies", ToArray(variant.Dependencies) },
			};
			if (!variant.Pdb.empty())
			{
				shader.insert("pdb", variant.Pdb);
				record.insert("pdb", variant.Pdb);
			}
			shaders.push_back(std::move(shader));
			state.push_back(std::move(record));
		}

		const std::string header = std::format("# Written by ksc from {}, so edits here get overwritten\n\n", desc.ShadersToml.filename().string());

		// The manifest goes last, so a reader never sees it name outputs not yet written
		if (!WriteIfChanged(statePath, header + ToText(toml::table{ { "shader", std::move(state) } })))
			return Error::Make("Couldn't write {}", statePath.string());
		if (!WriteIfChanged(manifestPath, header + ToText(toml::table{ { "shader", std::move(shaders) } })))
			return Error::Make("Couldn't write {}", manifestPath.string());

		RemoveOrphans(desc.OutDir, variants);

		std::ranges::sort(report.Compiled);
		report.Compiled.erase(std::ranges::unique(report.Compiled).begin(), report.Compiled.end());
		std::ranges::sort(report.Failures, {}, &ShaderBuildReport::Failure::Name);
		return report;
	}
}
