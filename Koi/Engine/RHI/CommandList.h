#pragma once
#include "Koi/Engine/RHI/Types.h"
#include "Koi/Engine/RHI/D3D12/Common.h"
#include "Koi/Engine/RHI/GpuProfiling.h"
#include <span>

namespace koi
{
	class GfxDevice;
	class CommandAllocator;

	class CommandList : NonCopyable
	{
	public:
		CommandList() = default;
		~CommandList() = default;

		[[nodiscard]] inline dx12::GraphicsCommandList* GetNative() const noexcept { return m_cmdList.Get(); }
		[[nodiscard]] inline dx12::CommandList* GetNativeBase() const noexcept { return m_cmdList.Get(); }
		[[nodiscard]] TracyD3D12Ctx GetProfilerCtx() const noexcept;
		[[nodiscard]] GpuTimers& GetGpuTimers() const noexcept;

		void Init(GfxDevice& device, CommandAllocator& allocator, CommandQueueType type, std::wstring_view debugName = L"");

		void Begin(u32 frameSlot);
		void End();

		void TransitionBarrier(TextureHandle h, ResourceState newState);
		void TransitionBarrier(BufferHandle  h, ResourceState newState);
		void TransitionBarriers(std::span<const TextureHandle> handles, ResourceState newState);

		void UAVBarrier(TextureHandle h);
		void UAVBarrier(BufferHandle  h);

		void FlushBarriers();

		void ClearRenderTarget(TextureHandle rt, const f32 color[4]);
		void ClearDepthStencil(TextureHandle ds, f32 depth = 1.0f, u8 stencil = 0);

		// State binding
		void SetRenderTarget(TextureHandle colorRT, TextureHandle depthRT = {});
		void SetRenderTarget(std::span<TextureHandle> colorRTs, TextureHandle depthRT = {});
		void SetViewport(f32 x, f32 y, f32 width, f32 height, f32 minDepth = 0.0f, f32 maxDepth = 1.0f);
		void SetScissor(u32 x, u32 y, u32 width, u32 height);
		void SetViewportAndScissor(u32 width, u32 height);
		void SetPipeline(PipelineHandle h);
		void SetVertexBuffer(u32 slot, BufferHandle h);
		void SetIndexBuffer(BufferHandle h);
		void SetRootConstants(const void* data, u32 count32BitValues, u32 destOffsetIn32BitValues = 0);

		void SetViewConstants(u64 gpuAddress);

		// Binds a storage buffer to u<slot> for the current pipeline. 0 binds nothing: the shader must not touch it
		void SetBuffer(u32 slot, u64 gpuAddress);

		// Draw
		void Draw(u32 vertexCount, u32 instanceCount = 1, u32 startVertex = 0, u32 startInstance = 0);
		void DrawIndexed(u32 indexCount, u32 instanceCount = 1, u32 startIndex = 0, i32 vertexOffset = 0, u32 startInstance = 0);
		void Dispatch(u32 groupsX, u32 groupsY = 1, u32 groupsZ = 1);

		// Copy
		void CopyBuffer(BufferHandle dst, u64 dstOffset, BufferHandle src, u64 srcOffset, u64 size);

	private:
		void BindViewConstants();
		void Transition(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after, bool writes);

	private:
		GfxDevice*                          m_device    = nullptr;
		CommandAllocator*                   m_allocator = nullptr;
		bool                                m_recording = false;
		bool                                m_computeBound = false;  // picks the root signature SetRootConstants writes to
		bool                                m_pipelineBound = false;
		u64                                 m_viewConstants = 0;
		ComPtr<dx12::GraphicsCommandList>   m_cmdList;
		std::vector<D3D12_RESOURCE_BARRIER> m_pendingBarriers;
	};
}
