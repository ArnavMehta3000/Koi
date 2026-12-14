#pragma once
#include "Koi/Engine/Core/Assert.h"
#include "Koi/Engine/Core/Types.h"
#include <concepts>
#include <cstddef>
#include <memory>
#include <tuple>
#include <type_traits>
#include <utility>

namespace koi { class AppBase; }

namespace koi::editor
{
	class Selection;
	class Toasts;
	class AssetDatabase;
	class ImportQueue;
	class InspectorRegistry;
	class PlaySession;
	class UndoStack;
	class SceneFiles;
	class CommandRegistry;
	class Grid;
	class SceneGizmos;
	class PanelManager;

	template<typename... Ts>
	struct ServiceList
	{
		using Storage = std::tuple<std::unique_ptr<Ts>...>;

		template<typename T>
		static constexpr bool kContains = (std::is_same_v<T, Ts> || ...);

		template<typename T>
		static consteval std::size_t IndexOf()
		{
			std::size_t index = 0;
			(void)((std::is_same_v<T, Ts> ? false : (++index, true)) && ...);
			return index;
		}
	};

	// Every editor service, in the order EditorApp adds them; destroyed in reverse
	using EditorServices = ServiceList<
		Selection,
		Toasts,
		AssetDatabase,
		ImportQueue,
		InspectorRegistry,
		PlaySession,
		UndoStack,
		SceneFiles,
		CommandRegistry,
		Grid,
		SceneGizmos,
		PanelManager>;

	class EditorContext : public NonCopyable, public NonMovable
	{
	public:
		explicit EditorContext(AppBase* game);
		~EditorContext();

		[[nodiscard]] AppBase* GetGame() const { return m_game; }

		template<typename T, typename... Args>
		T* Add(Args&&... args)
		{
			static_assert(EditorServices::kContains<T>, "Not an editor service: list it in EditorServices");
			KOI_ASSERT(m_added == EditorServices::IndexOf<T>(), "Editor services must be added in EditorServices order");

			std::unique_ptr<T>& slot = std::get<std::unique_ptr<T>>(m_services);
			if constexpr (std::constructible_from<T, EditorContext*, Args...>)
			{
				slot = std::make_unique<T>(this, std::forward<Args>(args)...);
			}
			else
			{
				slot = std::make_unique<T>(std::forward<Args>(args)...);
			}
			++m_added;
			return slot.get();
		}

		template<typename T>
		[[nodiscard]] T* Get() const
		{
			static_assert(EditorServices::kContains<T>, "Not an editor service: list it in EditorServices");
			T* service = std::get<std::unique_ptr<T>>(m_services).get();
			KOI_ASSERT(service, "Editor service was used before it was added");
			return service;
		}

		void Tick(f32 dt);  // in list order
		void Shutdown();    // in reverse

	private:
		AppBase*                m_game = nullptr;
		EditorServices::Storage m_services;
		std::size_t             m_added = 0;
	};
}
