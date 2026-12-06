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

		D3D12_RESOURCE_STATES CurrentState = D3D12_RESOURCE_STATE_COMMON;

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
		D3D12_RESOURCE_STATES CurrentState  = D3D12_RESOURCE_STATE_COMMON;
		D3D12_GPU_VIRTUAL_ADDRESS GPUAddress = 0;
		void* MappedPtr                      = nullptr;   // Non-null for CpuToGpu / GpuToCpu

		DescriptorIndex CBVIndex = INVALID_DESCRIPTOR;
		DescriptorIndex SRVIndex = INVALID_DESCRIPTOR;
		DescriptorIndex UAVIndex = INVALID_DESCRIPTOR;
	};

	struct Pipeline
	{
		ComPtr<dx12::PipelineState> Pso;
		D3D_PRIMITIVE_TOPOLOGY      Topology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
		bool                        IsCompute = false;
	};
}
