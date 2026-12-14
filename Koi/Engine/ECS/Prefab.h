#pragma once
#include "Koi/Engine/Resources/PrefabAsset.h"
#include "Koi/Engine/Resources/AssetRef.h"
#include "Koi/Engine/ECS/ComponentSerializers.h"
#include "Koi/Engine/ECS/EntityBuilder.h"
#include "Koi/Engine/ECS/PrefabRegistry.h"
#include "Koi/Engine/ECS/World.h"
#include "Koi/Engine/Logging/Logger.h"
#include "Koi/Engine/Math/Transform.h"
#include "Koi/Engine/Core/ReflectSerializer.h"
#include <array>
#include <concepts>
#include <functional>
#include <span>
#include <string>
#include <tuple>
#include <utility>

namespace koi
{
	namespace internal
	{
		void WarnUndeclaredComponents(const toml::table& file, std::string_view path, std::span<const std::string_view> declared);
	}

	// Copies of a prefab's components | Allows OnSpawn to modify them before they are applied to entity
	template<typename... Cs>
	struct PrefabStaged
	{
		std::tuple<Transform, Cs...> Components;

		template<typename Comp>
		[[nodiscard]] Comp& Get() { return std::get<Comp>(Components); }
	};

	// C++ declares the components (Transform is implied), a .prefab.toml with `class = Derived::kKey` holds their values.
	// Derived may add `static void OnSpawn(Staged&, Args...)`, which World::Spawn's extra arguments go to
	template<typename Derived, typename... Cs>
	class Prefab : public IPrefabTemplate
	{
		static_assert((!std::same_as<Cs, Transform> && ...), "Transform is implied, don't list it");
		static_assert((CustomDeserializable<Cs> && ...), "Every prefab component needs a Serializer");

	public:
		using Staged = PrefabStaged<Cs...>;

		[[nodiscard]] std::string_view Class() const override { return Derived::kKey; }

		void Load(const toml::table& file, std::string_view path) override
		{
			std::apply([&](auto&... c) { (LoadComponent(file, path, c), ...); }, m_defaults);
			internal::WarnUndeclaredComponents(file, path, kComponentKeys);
		}

		template<typename C>
		[[nodiscard]] const C& GetDefault() const { return std::get<C>(m_defaults); }

		template<typename... Args>
		Entity Instantiate(World& world, Args&&... args) const
		{
			Staged staged{ m_defaults };

			// If we have a OnSpawn, fire that off here
			if constexpr (requires { &Derived::OnSpawn; })
			{
				static_assert(std::invocable<decltype(&Derived::OnSpawn), Staged&, Args...>, "Spawn's arguments don't match OnSpawn");
				Derived::OnSpawn(staged, std::forward<Args>(args)...);
			}
			else
			{
				static_assert(sizeof...(Args) == 0, "Spawn arguments need an OnSpawn to receive them");
			}

			const Entity e = world.Spawn(Derived::kKey);
			std::apply([&](auto&... c) { (e.Set(std::move(c)), ...); }, staged.Components);
			return e;
		}

	private:
		template<typename C>
		static void LoadComponent(const toml::table& file, std::string_view path, C& out)
		{
			const toml::node* node = file.get(C::kKey);
			if (!node) return;

			if (std::optional<C> value = Serializer<C>::Deserialize(*node))
			{
				out = std::move(*value);
			}
			else
			{
				KOI_LOG(Assets, Warn, "Prefab {} couldn't read its '{}' table, so it keeps the defaults", path, C::kKey);
			}
		}

	private:
		static constexpr std::array<std::string_view, sizeof...(Cs) + 1> kComponentKeys{ Transform::kKey, Cs::kKey... };

		std::tuple<Transform, Cs...> m_defaults;
	};

	// One .prefab.toml of class P, so it can sit in any component
	template<typename P>
	class PrefabRef
	{
	public:
		// An asset id, or a virtual path in hand-written files
		[[nodiscard]] static PrefabRef Load(std::string_view idOrPath)
		{
			PrefabRef ref;
			ref.m_ref = AssetRef<PrefabTemplate>::Load(idOrPath);
			if (ref.m_ref && !ref.Get())
			{
				KOI_LOG(Assets, Warn, "{} isn't a '{}' prefab", idOrPath, P::kKey);
				return {};
			}
			return ref;
		}

		[[nodiscard]] const P* Get() const
		{
			const PrefabTemplate* prefab = m_ref.Get();
			return prefab && prefab->Data && prefab->Data->Class() == P::kKey ? static_cast<const P*>(prefab->Data.get()) : nullptr;
		}

		[[nodiscard]] const AssetRef<PrefabTemplate>& GetAsset() const { return m_ref; }
		explicit operator bool() const { return Get() != nullptr; }
		bool operator==(const PrefabRef&) const = default;

	private:
		AssetRef<PrefabTemplate> m_ref;
	};

	template<typename P, typename... Args>
	Entity World::Spawn(const PrefabRef<P>& prefab, Args&&... args)
	{
		const P* source = prefab.Get();
		if (!source)
		{
			KOI_LOG(Scene, Warn, "Tried to spawn an empty '{}' prefab reference", P::kKey);
			return {};
		}
		return source->Instantiate(*this, std::forward<Args>(args)...);
	}
}

namespace koi
{
	template<typename P>
	struct Serializer<PrefabRef<P>>
	{
		static std::string Serialize(const PrefabRef<P>& ref)
		{
			const UUID id = ref.GetAsset().GetId();
			return id.is_nil() ? std::string(ref.GetAsset().GetPath()) : utils::ToString(id);
		}

		static std::optional<PrefabRef<P>> Deserialize(const toml::node& node)
		{
			const std::optional<std::string_view> id = node.value<std::string_view>();
			if (!id) return std::nullopt;
			return id->empty() ? PrefabRef<P>() : PrefabRef<P>::Load(*id);
		}
	};
}
