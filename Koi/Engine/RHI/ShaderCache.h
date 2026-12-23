#pragma once
#include "Koi/Engine/Core/Config.h"
#include "Koi/Engine/RHI/Types.h"
#include <span>
#include <unordered_map>

namespace koi
{
	struct ShaderDefine
	{
		std::string Name;
		std::string Value;

		[[nodiscard]] static ShaderDefine Parse(std::string_view text);
	};

	// Identifies one compiled variant of one shader source
	struct ShaderKey
	{
		std::string Path;       // virtual path, no extension
		ShaderType  Type        = ShaderType::Unknown;
		u64         DefinesHash = 0;

		bool operator==(const ShaderKey&) const = default;

		struct Hash
		{
			[[nodiscard]] size_t operator()(const ShaderKey& key) const noexcept;
		};
	};

	// Owns the bytecode of every shader variant loaded from the built Shaders/Manifest.toml of each scheme
	class ShaderCache : public NonCopyable
	{
	public:
		// *VS -> Vertex, *PS -> Pixel, etc
		[[nodiscard]] static ShaderType InferType(std::string_view path);

		// Sorts by name first
		[[nodiscard]] static u64 HashDefines(std::span<const ShaderDefine> defines);

		// Bytecode for a virtual path WITHOUT extension ("engine://Content/Shaders/MeshVS").
		// The span points into cache storage and stays valid until the cache is invalidated.
		// Empty on failure
		[[nodiscard]] std::span<const byte> GetShader(std::string_view virtualPathNoExt, std::span<const ShaderDefine> defines = {});

		// Reflection of the same variant. Zeroed when it failed to load
		[[nodiscard]] ShaderInfo GetInfo(std::string_view virtualPathNoExt, std::span<const ShaderDefine> defines = {});

		// Whether any variant of this shader is currently loaded. Path carries no extension
		[[nodiscard]] bool IsCompiled(std::string_view virtualPathNoExt) const;

		// Whether any Manifest.toml lists a variant of this shader
		[[nodiscard]] bool IsBuilt(std::string_view virtualPathNoExt);

#if KOI_WITH_EDITOR
		struct RebuildResult
		{
			std::vector<std::string> Changed;  // virtual paths, no extension
			u32                      Failed = 0;
		};

		RebuildResult Rebuild(bool force);
#endif

	private:
		struct Entry
		{
			std::vector<byte> Bytecode;
			ShaderInfo        Info;
		};

		// One record of a Manifest.toml, all paths virtual
		struct BuiltShader
		{
			std::string Bytecode;
			std::string Reflection;
		};

		void LoadManifests();
		[[nodiscard]] const Entry* Find(std::string_view virtualPathNoExt, std::span<const ShaderDefine> defines);
		[[nodiscard]] static bool LoadBuilt(const BuiltShader& built, Entry& outEntry);

	private:
		std::unordered_map<ShaderKey, Entry, ShaderKey::Hash>       m_entries;
		std::unordered_map<ShaderKey, BuiltShader, ShaderKey::Hash> m_built;
		bool                                                        m_manifestsLoaded = false;
#if KOI_WITH_EDITOR
		bool                                                        m_builtOnce = false;
#endif
	};
}
