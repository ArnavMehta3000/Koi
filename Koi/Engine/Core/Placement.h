#pragma once
#include "Koi/Engine/Core/Types.h"
#include <algorithm>
#include <optional>
#include <span>

namespace koi
{
	template<typename A> struct After  { using Anchor = A; static constexpr bool kAfter = true; };
	template<typename A> struct Before { using Anchor = A; static constexpr bool kAfter = false; };
}

namespace koi::utils
{
	// Where to insert next to anchor, or nullopt without it. `After` lands past anything already placed
	// after the anchor (anchorOf walks those chains), so entries sharing an anchor keep registration order
	template<typename Key, typename AnchorOf>
	[[nodiscard]] std::optional<size_t> PlacementIndex(std::span<const Key> order, Key anchor, bool after, AnchorOf&& anchorOf)
	{
		const auto it = std::ranges::find(order, anchor);
		if (it == order.end()) return std::nullopt;

		size_t index = static_cast<size_t>(it - order.begin());
		if (!after) return index;

		const auto placedUnder = [&](Key key)
		{
			for (std::optional<Key> a = anchorOf(key); a; a = anchorOf(*a))
			{
				if (*a == anchor) return true;
			}
			return false;
		};
		for (++index; index < order.size() && placedUnder(order[index]); ++index) { /* Empty on purpose */ }
		return index;
	}
}
