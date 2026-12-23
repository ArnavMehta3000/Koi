#pragma once
#include "Koi/Engine/RHI/Types.h"
#include "Koi/Engine/RHI/DX12Common.h"
#include <array>

namespace koi
{
	struct Texture
	{
		ComPtr<dx12::Resource> Resource;
		TextureDesc Desc;

		ResourceState CurrentState = ResourceState::Common;

		DescriptorIndex SRVIndex = INVALID_DESCRIPTOR;
		DescriptorIndex RTVIndex = INVALID_DESCRIPTOR;
		DescriptorIndex DSVIndex = INVALID_DESCRIPTOR;

		// One UAV per mip, filled up to Desc.MipLevels
		std::array<DescriptorIndex, MAX_TEXTURE_MIPS> MipUAVs = MakeInvalidUAVs();

		bool IsSwapChainImage = false;  // Lifetime is managed by the swap chain

		[[nodiscard]] DescriptorIndex UAV(u32 mip = 0) const noexcept { return mip < MAX_TEXTURE_MIPS ? MipUAVs[mip] : INVALID_DESCRIPTOR; }

	private:
		static constexpr std::array<DescriptorIndex, MAX_TEXTURE_MIPS> MakeInvalidUAVs()
		{
			std::array<DescriptorIndex, MAX_TEXTURE_MIPS> uavs{};
			uavs.fill(INVALID_DESCRIPTOR);
			return uavs;
		}
	};

	struct Buffer
	{
		ComPtr<dx12::Resource> Resource;
		BufferDesc Desc;
		ResourceState CurrentState = ResourceState::Common;
		u64 GPUAddress             = 0;
		void* MappedPtr            = nullptr;   // Non-null for CpuToGpu / GpuToCpu

		DescriptorIndex CBVIndex = INVALID_DESCRIPTOR;
		DescriptorIndex SRVIndex = INVALID_DESCRIPTOR;
		DescriptorIndex UAVIndex = INVALID_DESCRIPTOR;
	};

	struct Pipeline
	{
		ComPtr<dx12::PipelineState> Pso;
		PrimitiveTopology           Topology  = PrimitiveTopology::TriangleList;
		bool                        IsCompute = false;
	};
}
