#pragma once
#include "Koi/Engine/RHI/D3D12/Common.h"
#include "Koi/Engine/RHI/Types.h"

namespace koi
{
	class GfxDevice;

	class CommandAllocator : NonCopyable
	{
	public:
		CommandAllocator() = default;
		~CommandAllocator() = default;

		void Init(GfxDevice& device, CommandQueueType type, std::wstring_view debugName = L"");

		// Reset the allocator for the given frame slot. GPU must be idle on that slot.
		void Reset(u32 frameSlot);

		[[nodiscard]] dx12::CommandAllocator* Get(u32 frameSlot) const noexcept
		{
			return m_allocators[frameSlot].Get();
		}

	private:
		std::array<ComPtr<dx12::CommandAllocator>, FRAMES_IN_FLIGHT> m_allocators;
	};
}
