#pragma once
#include "Koi/Engine/Logging/Logger.h"
#include <concepts>
#include <string_view>

namespace koi
{
	struct Registries;

	// A module is a struct with kName + a static Register(Registries&); an editor half, if any, is a nested `Editor` type
	template<typename M>
	concept Module = requires(Registries& r)
	{
		{ M::kName } -> std::convertible_to<std::string_view>;
		M::Register(r);
	};

	template<Module... Ms>
	struct ModuleList
	{
		static void Register(Registries& r) { (RegisterOne<Ms>(r), ...); }

	private:
		template<Module M>
		static void RegisterOne(Registries& r)
		{
			KOI_LOG(Engine, Debug, "Registering module '{}'", std::string_view(M::kName));
			M::Register(r);
		}
	};
}
