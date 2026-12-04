#include "Koi/Tools/ShaderCompiler/ShaderReflection.h"

namespace koi
{
	std::string_view ShaderReflection::GetStageName(ShaderStage stage)
	{
		constexpr std::array<std::string_view, 6> kNames{ "Vertex", "Hull", "Domain", "Geometry", "Pixel", "Compute" };
		return kNames[static_cast<size_t>(stage)];
	}

	toml::table ShaderReflection::ToToml() const
	{
		toml::table table
		{
			{ "stage", GetStageName(Stage) },
			{ "entry", Entry },
			{ "model", Model },
			{ "hash",  Hash },
		};

		if (Stage == ShaderStage::Compute)
		{
			table.insert("numthreads", toml::array{ i64(NumThreads[0]), i64(NumThreads[1]), i64(NumThreads[2]) });
		}
		return table;
	}
}
