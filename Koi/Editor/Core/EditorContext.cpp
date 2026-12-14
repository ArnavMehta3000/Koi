#include "Koi/Editor/Core/EditorContext.h"

#include "Koi/Editor/Assets/AssetDatabase.h"
#include "Koi/Editor/Assets/ImportQueue.h"
#include "Koi/Editor/Core/CommandRegistry.h"
#include "Koi/Editor/Core/PanelManager.h"
#include "Koi/Editor/Inspectors/InspectorRegistry.h"
#include "Koi/Editor/PlaySession.h"
#include "Koi/Editor/Rendering/Grid.h"
#include "Koi/Editor/Rendering/SceneGizmos.h"
#include "Koi/Editor/SceneFiles.h"
#include "Koi/Editor/Selection.h"
#include "Koi/Editor/Toasts.h"
#include "Koi/Editor/Undo/UndoStack.h"

namespace koi::editor
{
	namespace
	{
		constexpr std::size_t kServiceCount = std::tuple_size_v<EditorServices::Storage>;

		template<typename Fn, std::size_t... Is>
		void ForEachReverse(EditorServices::Storage& services, Fn&& fn, std::index_sequence<Is...>)
		{
			(fn(std::get<kServiceCount - 1 - Is>(services)), ...);
		}
	}

	EditorContext::EditorContext(AppBase* game) : m_game(game) {}

	EditorContext::~EditorContext()
	{
		ForEachReverse(m_services, [](auto& service) { service.reset(); }, std::make_index_sequence<kServiceCount>{});
	}

	void EditorContext::Tick(f32 dt)
	{
		const auto tick = [dt](auto& service)
		{
			if constexpr (requires { service->OnTick(dt); })
			{
				if (service) service->OnTick(dt);
			}
		};
		std::apply([&](auto&... services) { (tick(services), ...); }, m_services);
	}

	void EditorContext::Shutdown()
	{
		const auto shutdown = [](auto& service)
		{
			if constexpr (requires { service->OnShutdown(); })
			{
				if (service) service->OnShutdown();
			}
		};
		ForEachReverse(m_services, shutdown, std::make_index_sequence<kServiceCount>{});
	}
}
