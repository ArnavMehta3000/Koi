#pragma once
#include "Koi/Engine/Core/Placement.h"
#include "Koi/Engine/Core/TypeIndex.h"
#include "Koi/Engine/RHI/RenderGraph/RenderGraph.h"
#include "Koi/Engine/Graphics/RenderPasses/PassData.h"
#include "Koi/Engine/Graphics/RenderView.h"
#include <concepts>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace koi
{
	class RenderScene;

	// Something that has a name and a record function
	template <typename T>
	concept RenderFeature = requires(T& feature, RenderGraph& graph, const RenderView& view, const RenderScene& scene)
	{
		{ T::kName } -> std::convertible_to<std::string_view>;
		feature.Record(graph, view, scene);
	};

	// The features of a pipeline, recorded in the order they were added
	class FeatureList : NonCopyable
	{
		struct Slot
		{
			virtual ~Slot() = default;
			virtual void Record(RenderGraph& graph, const RenderView& view, const RenderScene& scene) = 0;

			u32                Type = ~0u;
			std::string_view   Name;
			std::optional<u32> Anchor;  // the feature type a view extension placed it next to
		};

		template <RenderFeature T>
		struct Model final : Slot
		{
			template <typename... Args>
			explicit Model(Args&&... args) : Feature(std::forward<Args>(args)...)
			{
				Type = TypeOf<T>();
				Name = T::kName;
			}

			void Record(RenderGraph& graph, const RenderView& view, const RenderScene& scene) override { Feature.Record(graph, view, scene); }

			T Feature;
		};

	public:
		template <RenderFeature T>
		[[nodiscard]] static u32 TypeOf() { return internal::TypeIndex<FeatureList, T>(); }

		template <RenderFeature T, typename... Args>
		T& Add(Args&&... args)
		{
			auto& slot = m_features.emplace_back(std::make_unique<Model<T>>(std::forward<Args>(args)...));
			return static_cast<Model<T>&>(*slot).Feature;
		}

		template <RenderFeature T>
		[[nodiscard]] T* Find()
		{
			for (auto& slot : m_features)
			{
				if (slot->Type == TypeOf<T>())
					return &static_cast<Model<T>&>(*slot).Feature;
			}
			return nullptr;
		}

		void Record(RenderGraph& graph, const RenderView& view, const RenderScene& scene)
		{
			for (auto& slot : m_features)
			{
				graph.SetGroup(slot->Name);
				slot->Record(graph, view, scene);
			}
			graph.SetGroup({});
		}

		[[nodiscard]] std::string Names() const
		{
			std::string names;
			for (const auto& slot : m_features)
			{
				if (!names.empty()) names += ", ";
				names += slot->Name;
			}
			return names;
		}

		// Moves other's features next to the anchor type; false (other untouched) without one
		bool Splice(FeatureList& other, u32 anchor, bool after)
		{
			std::vector<u32> order;
			order.reserve(m_features.size());
			for (const auto& slot : m_features)
			{
				order.push_back(slot->Type);
			}

			const auto anchorOf = [&](u32 type) -> std::optional<u32>
			{
				const auto it = std::ranges::find(m_features, type, [](const auto& slot) { return slot->Type; });
				return it != m_features.end() ? (*it)->Anchor : std::nullopt;
			};
			const std::optional<size_t> index = utils::PlacementIndex<u32>(order, anchor, after, anchorOf);
			if (!index) return false;

			for (auto& slot : other.m_features)
			{
				slot->Anchor = anchor;
			}
			m_features.insert(m_features.begin() + *index,
				std::make_move_iterator(other.m_features.begin()), std::make_move_iterator(other.m_features.end()));
			other.m_features.clear();
			return true;
		}

		inline void Clear() { m_features.clear(); }

	private:
		std::vector<std::unique_ptr<Slot>> m_features;
	};

	// After<F> / Before<F> of a render feature
	template <typename P>
	concept FeaturePlacement = Placement<P> && RenderFeature<typename P::Anchor>;

	// Adds features to a view, spliced next to the extension's anchor feature
	using ViewExtension = std::function<void(FeatureList&)>;
}
