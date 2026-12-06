#pragma once
#include "Koi/Engine/Graphics/RenderFeature.h"

namespace koi
{
	class RenderScene;

	class SkyPass
	{
	public:
		static constexpr std::string_view kName = "Sky";

		void Record(RenderGraph& graph, const RenderView& view, const RenderScene& scene);
	};
}
