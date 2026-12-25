#include "Koi/Engine/RHI/CommandList.h"
#include "Koi/Engine/Core/Assert.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/RHI/D3D12/CommandAllocator.h"
#include "Koi/Engine/RHI/D3D12/DescriptorHeap.h"
#include "Koi/Engine/RHI/Device.h"
#include "Koi/Engine/RHI/D3D12/Convert.h"
#include "Koi/Engine/RHI/Resources.h"
#include <ranges>
#include <utility>

#pragma warning(push)
#pragma warning(disable: 6011)  // warning C6011: Dereferencing NULL pointer (I handle this with asserts instead)

namespace koi
{
	void CommandList::Init(GfxDevice& device, CommandAllocator& allocator, CommandQueueType type, std::wstring_view debugName)
	{
		m_device = &device;
		m_allocator = &allocator;

		DX_CHECK(device.GetNative()->CreateCommandList(
			0, utils::ToD3D12(type), allocator.Get(0), nullptr, IID_PPV_ARGS(&m_cmdList)));

		// Created in the recording state; close it so Begin() can reopen uniformly.
		DX_CHECK(m_cmdList->Close());

		if (!debugName.empty())
			m_cmdList->SetName(debugName.data());

		m_pendingBarriers.reserve(16);
	}

	TracyD3D12Ctx CommandList::GetProfilerCtx() const noexcept
	{
		return m_device ? m_device->GetProfilerCtx() : nullptr;
	}

	GpuTimers& CommandList::GetGpuTimers() const noexcept
	{
		return m_device->GetGpuTimers();
	}

	void CommandList::Begin(u32 frameSlot)
	{
		ZoneScoped;
		KOI_ASSERT(!m_recording);
		KOI_ASSERT(m_allocator && m_cmdList);

		m_allocator->Reset(frameSlot);
		DX_CHECK(m_cmdList->Reset(m_allocator->Get(frameSlot), nullptr));

		// Bind shader-visible heaps so SRV/UAV/CBV and sampler descriptors are usable.
		const std::array heaps =
		{
			m_device->ResourceHeap().GetHeap(),
			m_device->SamplerHeap().GetHeap(),
			// Other heaps are not marked as shader visible
		};
		m_cmdList->SetDescriptorHeaps(static_cast<u32>(heaps.size()), heaps.data());

		m_recording     = true;
		m_computeBound  = false;
		m_pipelineBound = false;
		m_viewConstants = 0;
	}

	void CommandList::End()
	{
		ZoneScoped;
		KOI_ASSERT(m_recording);
		FlushBarriers();
		DX_CHECK(m_cmdList->Close());
		m_recording = false;
	}

	void CommandList::TransitionBarrier(TextureHandle h, ResourceState newState)
	{
		Texture* tex = m_device->Get(h);
		if (!tex || !tex->Resource) return;

		const ResourceState oldState = std::exchange(tex->CurrentState, newState);
		const bool writes            = oldState == ResourceState::ShaderWrite || newState == ResourceState::ShaderWrite;
		Transition(tex->Resource.Get(), utils::ToD3D12(oldState), utils::ToD3D12(newState), writes);
	}

	void CommandList::TransitionBarrier(BufferHandle h, ResourceState newState)
	{
		Buffer* buf = m_device->Get(h);
		if (!buf || !buf->Resource) return;

		const ResourceState oldState = std::exchange(buf->CurrentState, newState);
		const bool writes            = oldState == ResourceState::ShaderWrite || newState == ResourceState::ShaderWrite;
		Transition(buf->Resource.Get(), utils::ToD3D12Buffer(oldState), utils::ToD3D12Buffer(newState), writes);
	}

	void CommandList::Transition(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after, bool writes)
	{
		// Two of our states can be one D3D12 state, and it rejects a transition between equal ones
		if (before != after)
		{
			m_pendingBarriers.push_back(CD3DX12_RESOURCE_BARRIER::Transition(resource, before, after));
		}
		else if (writes)
		{
			m_pendingBarriers.push_back(CD3DX12_RESOURCE_BARRIER::UAV(resource));  // the state stays, the order still matters
		}
	}

	void CommandList::TransitionBarriers(std::span<const TextureHandle> handles, ResourceState newState)
	{
		for (TextureHandle h : handles)
			TransitionBarrier(h, newState);
	}

	void CommandList::UAVBarrier(TextureHandle h)
	{
		Texture* tex = m_device->Get(h);
		if (!tex || !tex->Resource) return;

		m_pendingBarriers.push_back(CD3DX12_RESOURCE_BARRIER::UAV(tex->Resource.Get()));
	}

	void CommandList::UAVBarrier(BufferHandle h)
	{
		Buffer* buf = m_device->Get(h);
		if (!buf || !buf->Resource) return;

		m_pendingBarriers.push_back(CD3DX12_RESOURCE_BARRIER::UAV(buf->Resource.Get()));
	}

	void CommandList::FlushBarriers()
	{
		if (m_pendingBarriers.empty()) return;

		m_cmdList->ResourceBarrier(static_cast<u32>(m_pendingBarriers.size()), m_pendingBarriers.data());
		m_pendingBarriers.clear();
	}

	void CommandList::ClearRenderTarget(TextureHandle rt, const f32 color[4])
	{
		Texture* tex = m_device->Get(rt);

		KOI_ASSERT(tex && tex->Resource, "Trying to clear an invalid texture");
		KOI_ASSERT(tex->RTVIndex != INVALID_DESCRIPTOR, "Texture had no attached RTV");

		TransitionBarrier(rt, ResourceState::RenderTarget);
		FlushBarriers();

		const auto cpuHandle = m_device->RTVHeap().CpuHandle(tex->RTVIndex);
		m_cmdList->ClearRenderTargetView(cpuHandle, color, 0, nullptr);
	}

	void CommandList::ClearDepthStencil(TextureHandle ds, f32 depth, u8 stencil)
	{
		Texture* tex = m_device->Get(ds);

		KOI_ASSERT(tex && tex->Resource, "Trying to clear an invalid depth texture");
		KOI_ASSERT(tex->DSVIndex != INVALID_DESCRIPTOR, "Texture had no attached DSV");

		TransitionBarrier(ds, ResourceState::DepthWrite);
		FlushBarriers();

		const auto cpuHandle = m_device->DSVHeap().CpuHandle(tex->DSVIndex);
		m_cmdList->ClearDepthStencilView(cpuHandle, D3D12_CLEAR_FLAG_DEPTH, depth, stencil, 0, nullptr);
	}

	void CommandList::SetRenderTarget(TextureHandle colorRT, TextureHandle depthRT)
	{
		FlushBarriers();

		D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle{};
		D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle{};

		if (Texture* tex = m_device->Get(colorRT))
		{
			KOI_ASSERT(tex->RTVIndex != INVALID_DESCRIPTOR, "SetRenderTarget: invalid color RT");
			rtvHandle = m_device->RTVHeap().CpuHandle(tex->RTVIndex);
		}

		if (Texture* tex = m_device->Get(depthRT))
		{
			KOI_ASSERT(tex->DSVIndex != INVALID_DESCRIPTOR, "SetRenderTarget: invalid depth RT");
			dsvHandle = m_device->DSVHeap().CpuHandle(tex->DSVIndex);
		}

		m_cmdList->OMSetRenderTargets(
			colorRT ? 1 : 0,
			colorRT ? &rtvHandle : nullptr,
			FALSE,
			depthRT ? &dsvHandle : nullptr);
	}

	void CommandList::SetRenderTarget(std::span<TextureHandle> colorRTs, TextureHandle depthRT)
	{
		KOI_ASSERT(colorRTs.size() <= MAX_RENDER_TARGETS, "SetRenderTarget: too many color RTs");

		FlushBarriers();

		std::array<D3D12_CPU_DESCRIPTOR_HANDLE, MAX_RENDER_TARGETS> rtvHandles{};
		D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle{};

		for (const auto& [i, handle] : std::views::enumerate(colorRTs) | std::views::as_const)
		{
			if (Texture* tex = m_device->Get(colorRTs[i]))
			{
				KOI_ASSERT(tex->RTVIndex != INVALID_DESCRIPTOR, "SetRenderTarget: invalid color RT");
				rtvHandles[i] = m_device->RTVHeap().CpuHandle(tex->RTVIndex);
			}
		}

		if (Texture* tex = m_device->Get(depthRT))
		{
			KOI_ASSERT(tex->DSVIndex != INVALID_DESCRIPTOR, "SetRenderTarget: invalid depth RT");
			dsvHandle = m_device->DSVHeap().CpuHandle(tex->DSVIndex);
		}

		m_cmdList->OMSetRenderTargets(
			static_cast<u32>(colorRTs.size()),
			rtvHandles.data(),
			FALSE,
			depthRT ? &dsvHandle : nullptr);
	}

	void CommandList::SetViewport(f32 x, f32 y, f32 width, f32 height, f32 minDepth, f32 maxDepth)
	{
		D3D12_VIEWPORT vp = { x, y, width, height, minDepth, maxDepth };
		m_cmdList->RSSetViewports(1, &vp);
	}

	void CommandList::SetScissor(u32 x, u32 y, u32 width, u32 height)
	{
		D3D12_RECT rect = { static_cast<LONG>(x), static_cast<LONG>(y),
		                    static_cast<LONG>(x + width), static_cast<LONG>(y + height) };
		m_cmdList->RSSetScissorRects(1, &rect);
	}

	void CommandList::SetViewportAndScissor(u32 width, u32 height)
	{
		SetViewport(0.0f, 0.0f, static_cast<f32>(width), static_cast<f32>(height));
		SetScissor(0, 0, width, height);
	}

	void CommandList::SetPipeline(PipelineHandle h)
	{
		Pipeline* pipeline = m_device->Get(h);
		KOI_ASSERT(pipeline && pipeline->Pso, "SetPipeline: invalid pipeline handle");

		m_cmdList->SetPipelineState(pipeline->Pso.Get());
		m_computeBound = pipeline->IsCompute;

		// Graphics and compute each have their own root signature slot
		if (m_computeBound)
		{
			m_cmdList->SetComputeRootSignature(m_device->GetRootSignature());
		}
		else
		{
			m_cmdList->SetGraphicsRootSignature(m_device->GetRootSignature());
			m_cmdList->IASetPrimitiveTopology(utils::ToD3D12(pipeline->Topology));
		}

		m_pipelineBound = true;
		BindViewConstants();
	}

	void CommandList::SetViewConstants(u64 gpuAddress)
	{
		KOI_ASSERT(gpuAddress % D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT == 0, "View constants must be 256-byte aligned");
		m_viewConstants = gpuAddress;
		if (m_pipelineBound)
		{
			BindViewConstants();
		}
	}

	void CommandList::BindViewConstants()
	{
		if (!m_viewConstants) return;

		if (m_computeBound)
		{
			m_cmdList->SetComputeRootConstantBufferView(ROOT_SLOT_VIEW, m_viewConstants);
		}
		else
		{
			m_cmdList->SetGraphicsRootConstantBufferView(ROOT_SLOT_VIEW, m_viewConstants);
		}
	}

	void CommandList::SetBuffer(u32 slot, u64 gpuAddress)
	{
		KOI_ASSERT(m_pipelineBound, "SetBuffer needs a pipeline bound");
		KOI_ASSERT(slot < MAX_BOUND_BUFFERS, "SetBuffer: slot out of range");

		if (m_computeBound)
		{
			m_cmdList->SetComputeRootUnorderedAccessView(ROOT_SLOT_BUFFERS + slot, gpuAddress);
		}
		else
		{
			m_cmdList->SetGraphicsRootUnorderedAccessView(ROOT_SLOT_BUFFERS + slot, gpuAddress);
		}
	}

	void CommandList::SetVertexBuffer(u32 slot, BufferHandle h)
	{
		Buffer* buf = m_device->Get(h);
		KOI_ASSERT(buf && buf->Resource, "SetVertexBuffer: invalid buffer");
		KOI_ASSERT(buf->Desc.Stride > 0, "SetVertexBuffer: buffer has no stride");

		D3D12_VERTEX_BUFFER_VIEW view
		{
			.BufferLocation = buf->GPUAddress,
			.SizeInBytes    = static_cast<u32>(buf->Desc.Size),
			.StrideInBytes  = buf->Desc.Stride,
		};
		m_cmdList->IASetVertexBuffers(slot, 1, &view);
	}

	void CommandList::SetIndexBuffer(BufferHandle h)
	{
		Buffer* buf = m_device->Get(h);
		KOI_ASSERT(buf && buf->Resource, "SetIndexBuffer: invalid buffer");

		const DXGI_FORMAT fmt = (buf->Desc.Stride == sizeof(u16))
			? DXGI_FORMAT_R16_UINT
			: DXGI_FORMAT_R32_UINT;

		D3D12_INDEX_BUFFER_VIEW view
		{
			.BufferLocation = buf->GPUAddress,
			.SizeInBytes    = static_cast<u32>(buf->Desc.Size),
			.Format         = fmt,
		};
		m_cmdList->IASetIndexBuffer(&view);
	}

	void CommandList::SetRootConstants(const void* data, u32 count32BitValues, u32 destOffsetIn32BitValues)
	{
		if (m_computeBound)
		{
			m_cmdList->SetComputeRoot32BitConstants(ROOT_SLOT_CONSTANTS, count32BitValues, data, destOffsetIn32BitValues);
		}
		else
		{
			m_cmdList->SetGraphicsRoot32BitConstants(ROOT_SLOT_CONSTANTS, count32BitValues, data, destOffsetIn32BitValues);
		}
	}

	void CommandList::Dispatch(u32 groupsX, u32 groupsY, u32 groupsZ)
	{
		KOI_ASSERT(m_computeBound, "Dispatch needs a compute pipeline bound");
		FlushBarriers();
		m_cmdList->Dispatch(groupsX, groupsY, groupsZ);
	}

	void CommandList::Draw(u32 vertexCount, u32 instanceCount, u32 startVertex, u32 startInstance)
	{
		FlushBarriers();
		m_cmdList->DrawInstanced(vertexCount, instanceCount, startVertex, startInstance);
	}

	void CommandList::DrawIndexed(u32 indexCount, u32 instanceCount, u32 startIndex, i32 vertexOffset, u32 startInstance)
	{
		FlushBarriers();
		m_cmdList->DrawIndexedInstanced(indexCount, instanceCount, startIndex, vertexOffset, startInstance);
	}

	void CommandList::CopyBuffer(BufferHandle dst, u64 dstOffset, BufferHandle src, u64 srcOffset, u64 size)
	{
		Buffer* dstBuf = m_device->Get(dst);
		Buffer* srcBuf = m_device->Get(src);
		KOI_ASSERT(dstBuf && srcBuf, "CopyBuffer: invalid buffer handle(s)");

		FlushBarriers();
		m_cmdList->CopyBufferRegion(
			dstBuf->Resource.Get(), dstOffset,
			srcBuf->Resource.Get(), srcOffset,
			size);
	}
}

#pragma warning(pop)
