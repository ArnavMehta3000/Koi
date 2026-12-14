#pragma once
#include "Koi/Engine/Assets/AssetHandles.h"
#include "Koi/Engine/Assets/AssetKey.h"
#include "Koi/Engine/Core/UUID.h"
#include <string_view>
#include <utility>

namespace koi
{
	template<typename T>
	class AssetRef
	{
	public:
		using AssetType = T;

		AssetRef() = default;
		AssetRef(const AssetRef& other);
		AssetRef(AssetRef&& other) noexcept : m_handle(std::exchange(other.m_handle, {})) {}
		AssetRef& operator=(AssetRef other) noexcept { std::swap(m_handle, other.m_handle); return *this; }
		~AssetRef();

		// An asset id, or a virtual path in hand-written files. The type's fallback when it can't load
		[[nodiscard]] static AssetRef Load(std::string_view idOrPath);

		[[nodiscard]] const T*         Get() const;
		[[nodiscard]] AssetKey         GetKey() const;
		[[nodiscard]] std::string_view GetPath() const;
		[[nodiscard]] UUID             GetId() const;  // nil when the file isn't indexed

		[[nodiscard]] AssetHandle<T> GetHandle() const { return m_handle; }
		explicit operator bool() const { return static_cast<bool>(m_handle); }
		bool operator==(const AssetRef&) const = default;

	private:
		AssetHandle<T> m_handle;
	};
}
