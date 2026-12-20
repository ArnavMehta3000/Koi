#pragma once
#include "Koi/Engine/Diagnostics/CrashHandler.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/ECS/World.h"
#include "Koi/Engine/Runtime/Engine.h"

namespace koi
{
	class AssetRegistry;
	class InputManager;
	template<typename> class FactoryRegistry;

	struct SystemContext
	{
		World&         World;
		f32            DeltaTime;
		InputManager&  Input;
		AssetRegistry& Assets;
	};

	class ISystem;

	namespace internal
	{
		template<typename List> struct SystemIds;
		template<typename... Ts> struct SystemIds<SystemList<Ts...>>
		{
			static std::vector<u32> Get() { return { SystemIdOf<Ts>()... }; }
		};

		struct SystemTraits
		{
			u32              Id = 0;
			std::string_view Name;
			u32              (*RegisterPhase)(ECS&) = nullptr;
			std::vector<u32> After;
			std::vector<u32> Before;
		};
	}

	namespace internal
	{
		// False when the body threw, or was skipped because an earlier system already had
		template<typename Body>
		bool RunGuarded(World& world, std::string_view system, Body&& body)
		{
			if (world.HasSystemFailure()) return false;

			try
			{
				body();
				return true;
			}
			catch (const std::exception& e)
			{
				world.ReportSystemFailure(system, e.what(), CrashHandler::TraceOf(e));
			}
			catch (...)
			{
				world.ReportSystemFailure(system, "unknown exception", CrashHandler::LastThrowTrace());
			}
			return false;
		}
	}

	// A system picks its phase and ordering with member aliases that shadow these defaults:
	// `using Phase = koi::FixedUpdate;` and `using RunsAfter = koi::SystemList<PhysicsSystem>;`
	class ISystem : public NonCopyable
	{
		template<typename> friend class FactoryRegistry;
	public:
		using Phase      = koi::Update;
		using RunsAfter  = SystemList<>;
		using RunsBefore = SystemList<>;

		virtual ~ISystem() = default;

		[[nodiscard]] std::string_view Name() const { return m_traits.Name; }

		virtual void Build(World& world) = 0;

		// Bracket a play session. EndPlay runs before Stop restores the edit-time world
		virtual void OnBeginPlay(World& /*world*/) {}
		virtual void OnEndPlay(World& /*world*/) {}

	protected:
		// Adds body(const SystemContext&) to the system's phase, guarded so a throw stops the world, not the editor
		template<typename Body>
		void Schedule(World& world, Body body)
		{
			KOI_ASSERT(m_traits.RegisterPhase, "System built without SystemRegistry");

			ECS*           ecs    = &world.GetECS();
			InputManager&  input  = GEngine->GetSubsystem<InputManager>();
			AssetRegistry& assets = GEngine->GetSubsystem<AssetRegistry>();
			ecs->AddSystem(m_traits.RegisterPhase(*ecs), { m_traits.Id, Name(), m_traits.After, m_traits.Before,
				[this, ecs, &input, &assets, body = std::move(body)](f32 dt) mutable
				{
					KOI_SCOPE_TRANSIENT(Name());
					World& current = ecs->GetWorld();
					const SystemContext ctx{ current, dt, input, assets };
					internal::RunGuarded(current, Name(), [&] { body(ctx); });
				} });
		}

	private:
		template<typename T>
		void SetTraits()
		{
			m_traits.Id            = internal::SystemIdOf<T>();
			m_traits.Name          = internal::TypeName<T>();
			m_traits.RegisterPhase = [](ECS& ecs) { return ecs.RegisterPhase<typename T::Phase>(); };
			m_traits.After         = internal::SystemIds<typename T::RunsAfter>::Get();
			m_traits.Before        = internal::SystemIds<typename T::RunsBefore>::Get();
		}

	private:
		internal::SystemTraits m_traits;
	};

	// Runs Each() for every entity matching the component list
	template<typename... Components>
	class System : public ISystem
	{
	public:
		virtual void Each(const SystemContext& ctx, Entity e, Components&... components) = 0;

		void Build(World& world) override
		{
			Schedule(world, [this](const SystemContext& ctx)
			{
				ctx.World.GetECS().Each<Components...>([&](Entity e, Components&... components) { Each(ctx, e, components...); });
			});
		}
	};

	// Runs Run() once per tick of its phase, with no entity query
	class TaskSystem : public ISystem
	{
	public:
		virtual void Run(const SystemContext& ctx) = 0;

		void Build(World& world) override
		{
			Schedule(world, [this](const SystemContext& ctx) { Run(ctx); });
		}
	};
}
