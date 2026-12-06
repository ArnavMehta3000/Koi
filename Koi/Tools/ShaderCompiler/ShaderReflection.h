#pragma once
#include "Koi/Engine/Core/Types.h"
#include <array>
#include <string>
#include <string_view>
#include <vector>
#include <toml++/toml.hpp>

struct ID3D12ShaderReflection;

namespace koi
{
	enum class ShaderStage : u8 { Vertex, Hull, Domain, Geometry, Pixel, Compute };

	// Contents of <variant>.refl.toml post compile
	struct ShaderReflection
	{
		struct Parameter
		{
			std::string Semantic;
			u32         Index    = 0;
			u32         Register = 0;
			std::string Mask;  // "xyzw" subset
			std::string Type;  // "float", "uint", etc
		};

		struct Variable
		{
			std::string Name;          // struct members flatten to "g_root.Field"
			std::string Type;
			u32         Offset   = 0;  // from the start of the cbuffer
			u32         Size     = 0;  // top-level variables only
			u32         Elements = 0;  // array length, 0 when not an array
		};

		struct ConstantBuffer
		{
			std::string           Name;
			u32                   Space    = 0;
			u32                   Register = 0;
			u32                   Size     = 0;
			std::vector<Variable> Variables;
		};

		struct Resource
		{
			std::string Name;
			std::string Type;       // "cbuffer", "texture", "rw_structured", etc
			std::string Dimension;  // "texture2d", "buffer", (empty when it doesn't apply)
			u32         Space    = 0;
			u32         Register = 0;
			u32         Count    = 1;  // 0 is unbounded
		};

		ShaderStage        Stage = ShaderStage::Vertex;
		std::string        Entry;
		std::string        Model;       // shader profile
		std::string        Hash;        // DXC_OUT_SHADER_HASH (hex)
		std::array<u32, 3> NumThreads{};

		std::vector<std::string>    Features;  // D3D_SHADER_REQUIRES_* by name
		std::vector<Parameter>      Inputs;
		std::vector<Parameter>      Outputs;
		std::vector<ConstantBuffer> ConstantBuffers;
		std::vector<Resource>       Resources;

		[[nodiscard]] static std::string_view GetStageName(ShaderStage stage);

		// Fills numthreads, features, signatures, cbuffers and resources
		void Read(ID3D12ShaderReflection& reflector);

		[[nodiscard]] toml::table ToToml() const;
	};
}
