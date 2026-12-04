#pragma once
#include "Koi/Engine/Core/Types.h"
#include <array>
#include <string>
#include <string_view>
#include <toml++/toml.hpp>

namespace koi
{
	enum class ShaderStage : u8 { Vertex, Hull, Domain, Geometry, Pixel, Compute };

	// Contents of <variant>.refl.toml post compile
	struct ShaderReflection
	{
		ShaderStage        Stage = ShaderStage::Vertex;
		std::string        Entry;
		std::string        Model;       // shader profile
		std::string        Hash;        // DXC_OUT_SHADER_HASH (hex)
		std::array<u32, 3> NumThreads{};

		[[nodiscard]] static std::string_view GetStageName(ShaderStage stage);
		[[nodiscard]] toml::table ToToml() const;
	};
}
