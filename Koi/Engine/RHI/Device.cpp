#include "Koi/Engine/RHI/Device.h"
#include "Koi/Engine/RHI/DX12Convert.h"
#include "Koi/Engine/Core/Assert.h"
#include "Koi/Engine/Core/Patterns/Match.h"
#include "Koi/Engine/Diagnostics/Profiling.h"
#include "Koi/Engine/RHI/Resources.h"
#include "Koi/Engine/Logging/Logger.h"
#include "Koi/Engine/Math/Math.h"
#include "Koi/Engine/Text/StringUtils.h"
#include <comdef.h>
#include <dxgidebug.h>
#include <filesystem>
#include <format>
#include <ranges>

#define LOG_HANDLE_TRACE(msg, h) KOI_LOG(RHI, Trace, msg, (h).GetIndex(), (h).GetGeneration())

namespace koi
{
	namespace
	{
		CD3DX12FeatureSupport g_featureSupport;
		dx12::Device*         g_device = nullptr;  // for the removed reason when an HRESULT says the device is gone

		[[nodiscard]] bool IsDeviceRemoved(HRESULT hr)
		{
			return hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET || hr == DXGI_ERROR_DEVICE_HUNG;
		}

		std::string BreadcrumbOpName(D3D12_AUTO_BREADCRUMB_OP op)
		{
			switch (op)
			{
			case D3D12_AUTO_BREADCRUMB_OP_SETMARKER:                return "SetMarker";
			case D3D12_AUTO_BREADCRUMB_OP_BEGINEVENT:               return "BeginEvent";
			case D3D12_AUTO_BREADCRUMB_OP_ENDEVENT:                 return "EndEvent";
			case D3D12_AUTO_BREADCRUMB_OP_DRAWINSTANCED:            return "DrawInstanced";
			case D3D12_AUTO_BREADCRUMB_OP_DRAWINDEXEDINSTANCED:     return "DrawIndexedInstanced";
			case D3D12_AUTO_BREADCRUMB_OP_DISPATCH:                 return "Dispatch";
			case D3D12_AUTO_BREADCRUMB_OP_COPYBUFFERREGION:         return "CopyBufferRegion";
			case D3D12_AUTO_BREADCRUMB_OP_COPYTEXTUREREGION:        return "CopyTextureRegion";
			case D3D12_AUTO_BREADCRUMB_OP_COPYRESOURCE:             return "CopyResource";
			case D3D12_AUTO_BREADCRUMB_OP_CLEARRENDERTARGETVIEW:    return "ClearRenderTargetView";
			case D3D12_AUTO_BREADCRUMB_OP_CLEARUNORDEREDACCESSVIEW: return "ClearUnorderedAccessView";
			case D3D12_AUTO_BREADCRUMB_OP_CLEARDEPTHSTENCILVIEW:    return "ClearDepthStencilView";
			case D3D12_AUTO_BREADCRUMB_OP_RESOURCEBARRIER:          return "ResourceBarrier";
			case D3D12_AUTO_BREADCRUMB_OP_PRESENT:                  return "Present";
			case D3D12_AUTO_BREADCRUMB_OP_RESOLVEQUERYDATA:         return "ResolveQueryData";
			case D3D12_AUTO_BREADCRUMB_OP_BEGINSUBMISSION:          return "BeginSubmission";
			case D3D12_AUTO_BREADCRUMB_OP_ENDSUBMISSION:            return "EndSubmission";
			case D3D12_AUTO_BREADCRUMB_OP_BEGIN_COMMAND_LIST:       return "BeginCommandList";
			default:                                                return std::format("op {}", static_cast<i32>(op));
			}
		}

		std::string DredName(const char* a, const wchar_t* w)
		{
			if (a) return a;
			if (w) return utils::FromWide(w);
			return "<unnamed>";
		}

		void ReportBreadcrumbs(ID3D12DeviceRemovedExtendedData1& dred)
		{
			D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT1 output{};
			if (FAILED(dred.GetAutoBreadcrumbsOutput1(&output))) return;

			for (const D3D12_AUTO_BREADCRUMB_NODE1* node = output.pHeadAutoBreadcrumbNode; node; node = node->pNext)
			{
				const u32 done = node->pLastBreadcrumbValue ? *node->pLastBreadcrumbValue : 0;
				if (done >= node->BreadcrumbCount) continue;  // finished lists aren't the culprit

				// PIX events land here as contexts, so the last one at or before the failure names the pass
				std::string pass = "<no event>";
				for (u32 i = 0; i < node->BreadcrumbContextsCount; ++i)
				{
					const D3D12_DRED_BREADCRUMB_CONTEXT& ctx = node->pBreadcrumbContexts[i];
					if (ctx.BreadcrumbIndex <= done && ctx.pContextString)
					{
						pass = utils::FromWide(ctx.pContextString);
					}
				}

				KOI_LOG(RHI, Critical, "DRED: list '{}' on queue '{}' stopped at op {}/{} ({}), inside '{}'",
					DredName(node->pCommandListDebugNameA, node->pCommandListDebugNameW),
					DredName(node->pCommandQueueDebugNameA, node->pCommandQueueDebugNameW),
					done, node->BreadcrumbCount, BreadcrumbOpName(node->pCommandHistory[done]), pass);
			}
		}

		void ReportPageFault(ID3D12DeviceRemovedExtendedData1& dred)
		{
			D3D12_DRED_PAGE_FAULT_OUTPUT1 output{};
			if (FAILED(dred.GetPageFaultAllocationOutput1(&output)) || output.PageFaultVA == 0) return;

			KOI_LOG(RHI, Critical, "DRED: page fault at GPU VA 0x{:016X}", output.PageFaultVA);
			for (const D3D12_DRED_ALLOCATION_NODE1* n = output.pHeadExistingAllocationNode; n; n = n->pNext)
			{
				KOI_LOG(RHI, Critical, "DRED:   live allocation there: '{}'", DredName(n->ObjectNameA, n->ObjectNameW));
			}
			for (const D3D12_DRED_ALLOCATION_NODE1* n = output.pHeadRecentFreedAllocationNode; n; n = n->pNext)
			{
				KOI_LOG(RHI, Critical, "DRED:   recently freed there: '{}'", DredName(n->ObjectNameA, n->ObjectNameW));
			}
		}

		// No recovery: every handle would dangle, so this logs what DRED knows and the throw ends the app
		void ReportDeviceRemoved()
		{
			const HRESULT reason = g_device->GetDeviceRemovedReason();
			KOI_LOG(RHI, Critical, "D3D12 device removed, reason 0x{:08X} ({})", static_cast<u32>(reason), utils::FromWide(_com_error(reason).ErrorMessage()));

			Microsoft::WRL::ComPtr<ID3D12DeviceRemovedExtendedData1> dred;
			if (FAILED(g_device->QueryInterface(IID_PPV_ARGS(&dred)))) return;

			ReportBreadcrumbs(*dred.Get());
			ReportPageFault(*dred.Get());
		}

		D3D12_RESOURCE_FLAGS ToD3DFlags(TextureUsageFlag flag)
		{
			D3D12_RESOURCE_FLAGS f = D3D12_RESOURCE_FLAG_NONE;
			if (flag.Has(TextureUsage::RenderTarget)) f |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
			if (flag.Has(TextureUsage::DepthStencil)) f |= D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
			if (flag.Has(TextureUsage::ShaderWrite))  f |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
			if (flag.Has(TextureUsage::DepthStencil) && !flag.Has(TextureUsage::ShaderRead))
				f |= D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;

			return f;
		}

		// A sampleable depth texture needs three different DXGI formats over one resource:
		// - A typeless resource (so it can carry both views)
		// - A typed depth DSV to render into
		// - A typed float SRV to sample
		struct DepthFormats { DXGI_FORMAT Resource; DXGI_FORMAT Dsv; DXGI_FORMAT Srv; };
		DepthFormats MapDepthFormats(Format f)
		{
			switch (f)
			{
			case Format::D32_FLOAT:         return { DXGI_FORMAT_R32_TYPELESS,   DXGI_FORMAT_D32_FLOAT,         DXGI_FORMAT_R32_FLOAT };
			case Format::D24_UNORM_S8_UINT: return { DXGI_FORMAT_R24G8_TYPELESS, DXGI_FORMAT_D24_UNORM_S8_UINT, DXGI_FORMAT_R24_UNORM_X8_TYPELESS };
			case Format::D16_UNORM:         return { DXGI_FORMAT_R16_TYPELESS,   DXGI_FORMAT_D16_UNORM,         DXGI_FORMAT_R16_UNORM };
			default:                        return { utils::ToDXGIFormat(f), utils::ToDXGIFormat(f), utils::ToDXGIFormat(f) };
			}
		}

		void ReportLiveObjects()
		{
			ZoneScoped;

			Microsoft::WRL::ComPtr<IDXGIDebug1> debug;
			if (SUCCEEDED(::DXGIGetDebugInterface1(0, IID_PPV_ARGS(&debug))))
			{
				debug->ReportLiveObjects(
					DXGI_DEBUG_ALL,
					DXGI_DEBUG_RLO_FLAGS(DXGI_DEBUG_RLO_DETAIL | DXGI_DEBUG_RLO_IGNORE_INTERNAL)
				);
			}
		}

		void CALLBACK OnD3D12Message(D3D12_MESSAGE_CATEGORY, D3D12_MESSAGE_SEVERITY severity, D3D12_MESSAGE_ID id, LPCSTR description, void*)
		{
			switch (severity)
			{
			case D3D12_MESSAGE_SEVERITY_CORRUPTION: { KOI_LOG(RHI, Critical, "[D3D12] {} (id {})", description, static_cast<i32>(id)); break; }
			case D3D12_MESSAGE_SEVERITY_ERROR:      { KOI_LOG(RHI, Error, "[D3D12] {} (id {})",    description, static_cast<i32>(id)); break; }
			case D3D12_MESSAGE_SEVERITY_WARNING:    { KOI_LOG(RHI, Warn, "[D3D12] {} (id {})",     description, static_cast<i32>(id)); break; }
			case D3D12_MESSAGE_SEVERITY_INFO:       { KOI_LOG(RHI, Debug, "[D3D12] {}",             description); break; }
			default:                                { KOI_LOG(RHI, Trace, "[D3D12] {}",            description); break; }
			}
		}
	}

	void internal::ThrowHResult(HRESULT hr, const char* expr, const std::source_location& where)
	{
		if (IsDeviceRemoved(hr) && g_device)
		{
			ReportDeviceRemoved();
		}

		namespace fs = std::filesystem;

		const _com_error err(hr);
		throw GfxError(hr, std::format("{} failed with 0x{:08X} ({}) at {}:{}",
			expr, static_cast<u32>(hr), utils::FromWide(err.ErrorMessage()), fs::path(where.file_name()).filename().string(), where.line()));
	}

	GfxDevice::GfxDevice(const GfxDevice::Desc& desc)
		: m_desc(desc)
	{
		ZoneScoped;

		CreateFactory(desc.EnableDebugLayer);
		PickAdapter();
		CreateDevice();
		CreateQueues();
		CreateFences();
		CreateHeaps();
		CreateRootSignature();

		m_textures.Reserve(4096);
		m_buffers.Reserve(8192);
		m_pipelines.Reserve(512);

		m_uploadContext.Init(this);
	}

	GfxDevice::~GfxDevice()
	{
		ZoneScoped;

		KOI_LOG(RHI, Debug, "Destroying D3D12 device");

		m_uploadContext.Shutdown();
		WaitForIdle();

		// Drains outstanding timestamps and releases its query heap; must outlive nothing but
		// itself, and must go before the queue and device it was built against
		if (m_gpuProfilerCtx)
		{
			TracyD3D12Destroy(m_gpuProfilerCtx);
			m_gpuProfilerCtx = nullptr;
		}
		m_gpuTimers.Shutdown();

		FlushDeferredDeletions(~0ull);
		ReportLiveResources();

		if (m_fenceEvent)
		{
			::CloseHandle(m_fenceEvent);
			m_fenceEvent = nullptr;
		}

		m_frameFence    = nullptr;
		m_graphicsQueue = nullptr;
		m_rootSignature = nullptr;
		m_adapter       = nullptr;
		m_dxgiFactory   = nullptr;
		m_device        = nullptr;
		g_device        = nullptr;

		m_rtvHeap.Reset();
		m_dsvHeap.Reset();
		m_resourceHeap.Reset();
		m_samplerHeap.Reset();

		if (m_desc.EnableDebugLayer)
		{
			ReportLiveObjects();
		}

		// [NOTE]: Not clearing resource pool here
		KOI_LOG(RHI, Debug, "Finished destroying D3D12 device");
	}

	// Anything still here outlived its owner's Destroy() call, or was never destroyed at all.
	void GfxDevice::ReportLiveResources()
	{
		std::vector<std::string_view> live;

		m_textures.ForEach([&](TextureHandle, Texture& t)
		{
			if (!t.IsSwapChainImage)
				live.push_back(t.Desc.DebugName.empty() ? "<unnamed texture>" : t.Desc.DebugName);
		});

		m_buffers.ForEach([&](BufferHandle, Buffer& b)
		{
			live.push_back(b.Desc.DebugName.empty() ? "<unnamed buffer>" : b.Desc.DebugName);
		});

		m_pipelines.ForEach([&](PipelineHandle, Pipeline&) { live.push_back("<pipeline>"); });

		if (live.empty())
			return;

		KOI_LOG(RHI, Warn, "{} GPU resource(s) still live at device destruction:", live.size());
		for (const std::string_view name : live)
		{
			KOI_LOG(RHI, Warn, "\t{}", name);
		}
	}

	u64 GfxDevice::GetCompletedFenceValue() const noexcept
	{
		return m_frameFence ? m_frameFence->GetCompletedValue() : 0;
	}

	TextureHandle GfxDevice::RegisterSwapChainImage(ComPtr<dx12::Resource> resource, const TextureDesc& desc)
	{
		ZoneScoped;

		Texture tex
		{
			.Resource         = std::move(resource),
			.Desc             = desc,
			.CurrentState     = ResourceState::Present,
			.IsSwapChainImage = true
		};
		return m_textures.Emplace(tex);
	}

	TextureHandle GfxDevice::CreateTexture(const TextureDesc& desc)
	{
		ZoneScoped;

		Texture tex{ .Desc = desc, .IsSwapChainImage = false };

		const bool isDepth        = desc.Usage.Has(TextureUsage::DepthStencil);
		const bool isRenderTarget = desc.Usage.Has(TextureUsage::RenderTarget);
		const bool isShaderRead   = desc.Usage.Has(TextureUsage::ShaderRead);
		const bool isArray        = desc.DepthOrArray > 1;
		KOI_ASSERT(!desc.Cube || (desc.DepthOrArray == 6 && desc.Width == desc.Height), "Cube textures need 6 square slices");
		KOI_ASSERT(!isArray || (!isDepth && !isRenderTarget), "Array depth and render targets aren't supported");

		const DepthFormats depthFmts     = MapDepthFormats(desc.Format);
		const DXGI_FORMAT resourceFormat = (isDepth && isShaderRead)
			? depthFmts.Resource
			: utils::ToDXGIFormat(desc.Format);

		auto rd = CD3DX12_RESOURCE_DESC::Tex2D(
			resourceFormat,
			desc.Width, desc.Height,
			static_cast<u16>(desc.DepthOrArray),
			static_cast<u16>(desc.MipLevels),
			desc.SampleCount, 0U,  // [NOTE]: Sample quality is 0
			ToD3DFlags(desc.Usage),
			D3D12_TEXTURE_LAYOUT_UNKNOWN
		);

		CD3DX12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE_DEFAULT);
		ResourceState initialState = ResourceState::Common;

		// Debug layer will warn if I pass a different clear value
		D3D12_CLEAR_VALUE clearValue{};
		const D3D12_CLEAR_VALUE* pClearValue = nullptr;

		if (isDepth)
		{
			clearValue.Format               = utils::ToDXGIFormat(desc.Format);
			clearValue.DepthStencil.Depth   = 1.0f;
			clearValue.DepthStencil.Stencil = 0;
			pClearValue                     = &clearValue;
		}
		else if (isRenderTarget)
		{
			clearValue.Format   = utils::ToDXGIFormat(desc.Format);
			clearValue.Color[0] = 0.0f;
			clearValue.Color[1] = 0.0f;
			clearValue.Color[2] = 0.0f;
			clearValue.Color[3] = 1.0f;
			pClearValue         = &clearValue;
		}

		DX_CHECK(m_device->CreateCommittedResource(
			&heap, D3D12_HEAP_FLAG_NONE, &rd,
			utils::ToD3D12(initialState), pClearValue, IID_PPV_ARGS(&tex.Resource)));

		tex.CurrentState = initialState;
		if (!desc.DebugName.empty())
		{
			const std::wstring wname = utils::ToWide(desc.DebugName);
			tex.Resource->SetName(wname.c_str());
		}

		if (isDepth)
		{
			tex.DSVIndex = m_dsvHeap.Allocate();

			D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc
			{
				.Format        = utils::ToDXGIFormat(desc.Format),
				.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D,
				.Flags         = D3D12_DSV_FLAG_NONE,
			};
			m_device->CreateDepthStencilView(tex.Resource.Get(), &dsvDesc, m_dsvHeap.CpuHandle(tex.DSVIndex));
		}

		// Bindless: sampled textures get an SRV addressable via ResourceDescriptorHeap[].
		if (desc.Usage.Has(TextureUsage::ShaderRead))
		{
			tex.SRVIndex = m_resourceHeap.Allocate();

			// Depth resources are typeless, so the SRV must use the typed float view format
			D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc
			{
				.Format                  = isDepth ? depthFmts.Srv : utils::ToDXGIFormat(desc.Format),
				.ViewDimension           = D3D12_SRV_DIMENSION_TEXTURE2D,
				.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING,
				.Texture2D               = { .MostDetailedMip = 0, .MipLevels = desc.MipLevels },
			};
			if (desc.Cube)
			{
				srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
				srvDesc.TextureCube   = { .MostDetailedMip = 0, .MipLevels = desc.MipLevels };
			}
			else if (isArray)
			{
				srvDesc.ViewDimension  = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
				srvDesc.Texture2DArray = { .MostDetailedMip = 0, .MipLevels = desc.MipLevels, .FirstArraySlice = 0, .ArraySize = desc.DepthOrArray };
			}
			m_device->CreateShaderResourceView(tex.Resource.Get(), &srvDesc, m_resourceHeap.CpuHandle(tex.SRVIndex));
		}

		// Writable from compute as RWTexture2D (RWTexture2DArray for arrays and cubes), one view per mip
		if (desc.Usage.Has(TextureUsage::ShaderWrite))
		{
			KOI_ASSERT(!isDepth && desc.SampleCount == 1, "Depth and MSAA textures can't have a UAV");
			KOI_ASSERT(desc.MipLevels <= MAX_TEXTURE_MIPS, "Too many mips for a writable texture");

			for (u32 mip = 0; mip < desc.MipLevels; ++mip)
			{
				D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc
				{
					.Format        = utils::ToDXGIFormat(desc.Format),
					.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D,
					.Texture2D     = { .MipSlice = mip, .PlaneSlice = 0 },
				};
				if (isArray)
				{
					uavDesc.ViewDimension  = D3D12_UAV_DIMENSION_TEXTURE2DARRAY;
					uavDesc.Texture2DArray = { .MipSlice = mip, .FirstArraySlice = 0, .ArraySize = desc.DepthOrArray, .PlaneSlice = 0 };
				}

				tex.MipUAVs[mip] = m_resourceHeap.Allocate();
				m_device->CreateUnorderedAccessView(tex.Resource.Get(), nullptr, &uavDesc, m_resourceHeap.CpuHandle(tex.MipUAVs[mip]));
			}
		}

		if (isRenderTarget)
		{
			tex.RTVIndex = m_rtvHeap.Allocate();

			D3D12_RENDER_TARGET_VIEW_DESC rtvDesc
			{
				.Format        = utils::ToDXGIFormat(desc.Format),
				.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D,
			};
			m_device->CreateRenderTargetView(tex.Resource.Get(), &rtvDesc, m_rtvHeap.CpuHandle(tex.RTVIndex));
		}

		KOI_LOG(RHI, Trace, "Created texture '{}' ({}x{}, {} mip(s))",
			desc.DebugName.empty() ? "<unnamed>" : desc.DebugName, desc.Width, desc.Height, desc.MipLevels);

		return m_textures.Emplace(std::move(tex));
	}

	BufferHandle GfxDevice::CreateBuffer(const BufferDesc& desc)
	{
		ZoneScoped;

		Buffer buf{ .Desc = desc };

		D3D12_HEAP_TYPE heapType = D3D12_HEAP_TYPE_DEFAULT;
		ResourceState initialState = ResourceState::Common;

		switch (desc.Memory)
		{
		case MemoryUsage::CpuToGpu:
			heapType     = D3D12_HEAP_TYPE_UPLOAD;
			initialState = ResourceState::GenericRead;
			break;
		case MemoryUsage::GpuToCpu:
			heapType     = D3D12_HEAP_TYPE_READBACK;
			initialState = ResourceState::CopyDest;
			break;
		default: break;
		}

		// Align 256 if its a constant buffer
		const u64 allocSize = desc.Usage.Has(BufferUsage::Constant)
			? math::AlignGPU256(desc.Size)
			: desc.Size;

		CD3DX12_HEAP_PROPERTIES heap(heapType);
		CD3DX12_RESOURCE_DESC rd = CD3DX12_RESOURCE_DESC::Buffer(allocSize);

		// UPLOAD/READBACK heaps cannot host UAV (or RTV) resources - only add the UAV flag for
		// GPU-local Storage buffers; CPU-mapped Storage buffers (e.g. per-frame upload buffers) still
		// get their SRV below without it, since a UAV isn't needed for read-only structured-buffer access
		if (desc.Usage.Has(BufferUsage::Storage) && desc.Memory == MemoryUsage::GpuOnly)
			rd.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

		DX_CHECK(m_device->CreateCommittedResource(
			&heap, D3D12_HEAP_FLAG_NONE, &rd,
			utils::ToD3D12(initialState), nullptr, IID_PPV_ARGS(&buf.Resource)));

		buf.CurrentState = initialState;
		buf.GPUAddress   = buf.Resource->GetGPUVirtualAddress();

		if (desc.Memory == MemoryUsage::CpuToGpu)
		{
			CD3DX12_RANGE readRange(0, 0);
			DX_CHECK(buf.Resource->Map(0, &readRange, &buf.MappedPtr));
		}
		else if (desc.Memory == MemoryUsage::GpuToCpu)
		{
			DX_CHECK(buf.Resource->Map(0, nullptr, &buf.MappedPtr));
		}

		// Bindless: structured-buffer SRV so the buffer is addressable via ResourceDescriptorHeap[]
		if (desc.Usage.Has(BufferUsage::Storage) && desc.Stride > 0)
		{
			buf.SRVIndex = m_resourceHeap.Allocate();

			D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc
			{
				.Format                  = DXGI_FORMAT_UNKNOWN,
				.ViewDimension           = D3D12_SRV_DIMENSION_BUFFER,
				.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING,
				.Buffer =
				{
					.FirstElement        = 0,
					.NumElements         = static_cast<u32>(desc.Size / desc.Stride),
					.StructureByteStride = desc.Stride,
					.Flags               = D3D12_BUFFER_SRV_FLAG_NONE,
				},
			};
			m_device->CreateShaderResourceView(buf.Resource.Get(), &srvDesc, m_resourceHeap.CpuHandle(buf.SRVIndex));

			if (desc.Memory == MemoryUsage::GpuOnly)
			{
				buf.UAVIndex = m_resourceHeap.Allocate();

				D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc
				{
					.Format        = DXGI_FORMAT_UNKNOWN,
					.ViewDimension = D3D12_UAV_DIMENSION_BUFFER,
					.Buffer =
					{
						.FirstElement        = 0,
						.NumElements         = srvDesc.Buffer.NumElements,
						.StructureByteStride = desc.Stride,
					},
				};
				m_device->CreateUnorderedAccessView(buf.Resource.Get(), nullptr, &uavDesc, m_resourceHeap.CpuHandle(buf.UAVIndex));
			}
		}

		// Bindless: CBV so the buffer is addressable via ResourceDescriptorHeap[] as ConstantBuffer<T>.
		if (desc.Usage.Has(BufferUsage::Constant))
		{
			buf.CBVIndex = m_resourceHeap.Allocate();

			D3D12_CONSTANT_BUFFER_VIEW_DESC cbvDesc
			{
				.BufferLocation = buf.GPUAddress,
				.SizeInBytes    = static_cast<u32>(allocSize),
			};
			m_device->CreateConstantBufferView(&cbvDesc, m_resourceHeap.CpuHandle(buf.CBVIndex));
		}

		if (!desc.DebugName.empty())
		{
			const std::wstring wname = utils::ToWide(desc.DebugName);
			buf.Resource->SetName(wname.c_str());
		}

		KOI_LOG(RHI, Trace, "Created buffer '{}' ({} bytes, stride {})",
			desc.DebugName.empty() ? "<unnamed>" : desc.DebugName, allocSize, desc.Stride);

		return m_buffers.Emplace(std::move(buf));
	}

	void GfxDevice::Destroy(TextureHandle h)
	{
		ZoneScoped;

		if (m_textures.IsValid(h))
		{
			m_deletionQueue.push({ m_nextFenceValue, h });
			LOG_HANDLE_TRACE("Marked texture for deletion (Handle: idx={}, gen={})", h);
		}
		else
		{
			KOI_LOG(RHI, Error, "Trying to mark invalid texture for deletion (Handle: idx={}, gen={})", h.GetIndex(), h.GetGeneration());
		}
	}

	void GfxDevice::Destroy(BufferHandle h)
	{
		ZoneScoped;

		if (m_buffers.IsValid(h))
		{
			m_deletionQueue.push({ m_nextFenceValue, h });
			LOG_HANDLE_TRACE("Marked buffer for deletion (Handle: idx={}, gen={})", h);
		}
		else
		{
			KOI_LOG(RHI, Error, "Trying to mark invalid buffer for deletion (Handle: {})", h.GetId());
		}
	}

	void GfxDevice::GpuProfilerNewFrame()
	{
		m_gpuTimers.BeginFrame(GetCompletedFenceValue());

		DXGI_QUERY_VIDEO_MEMORY_INFO memory{};
		if (SUCCEEDED(m_adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &memory)))
		{
			FrameStats::Count("VRAM MB",        static_cast<i64>(memory.CurrentUsage >> 20));
			FrameStats::Count("VRAM Budget MB", static_cast<i64>(memory.Budget >> 20));
		}
		if (m_gpuProfilerCtx)
		{
			TracyD3D12NewFrame(m_gpuProfilerCtx);
		}
	}

	void GfxDevice::GpuProfilerCollect()
	{
		m_gpuTimers.EndFrame(m_nextFenceValue - 1);  // the value Present just signalled
		if (m_gpuProfilerCtx)
		{
			ZoneScoped;
			TracyD3D12Collect(m_gpuProfilerCtx);
		}
	}

	u64 GfxDevice::SignalFrame()
	{
		ZoneScoped;

		/// DevNote: This function tells the GPU to write the current counter value into the fence
		/// when it finishes all the work so far, then increments the counter.
		/// It also flushes the defferred deltion queue

		const u64 value = m_nextFenceValue++;
		DX_CHECK(m_graphicsQueue->Signal(m_frameFence.Get(), value));
		++m_frameIndex;
		FlushDeferredDeletions(m_frameFence->GetCompletedValue());
		return value;
	}

	void GfxDevice::WaitForFence(u64 fenceValue)
	{
		ZoneScoped;

		/// DevNote: This function checks if the GPU has already passed that (signalled) value
		/// If not, then it uses `SetEventOnCompletion` + `WaitForSingleObject` to block the CPU until it has
		/// This is the DX12 equivalent of DX11' `Flush()` stall, except I have the control here

		if (m_frameFence->GetCompletedValue() >= fenceValue) return;
		DX_CHECK(m_frameFence->SetEventOnCompletion(fenceValue, m_fenceEvent));
		::WaitForSingleObject(m_fenceEvent, INFINITE);
	}

	void GfxDevice::WaitForIdle()
	{
		ZoneScoped;

		///DevNote: This is the nuclear option, it signal a new value and immediately waits for it
		/// draining the entire GPU pipeline. Used before resize and shutdown

		const u64 value = m_nextFenceValue++;
		DX_CHECK(m_graphicsQueue->Signal(m_frameFence.Get(), value));
		KOI_LOG(RHI, Trace, "WaitForIdle: draining GPU to fence {}", value);
		WaitForFence(value);
	}

	void GfxDevice::FlushPendingDeletions()
	{
		FlushDeferredDeletions(~0ull);
	}

	void GfxDevice::Destroy(PipelineHandle h)
	{
		ZoneScoped;

		if (m_pipelines.IsValid(h))
		{
			m_deletionQueue.push({ m_nextFenceValue, h });
			LOG_HANDLE_TRACE("Marked pipeline for deletion (Handle: idx={}, gen={})", h);
		}
		else
		{
			KOI_LOG(RHI, Error, "Trying to mark invalid pipeline for deletion (Handle: idx={}, gen={})", h.GetIndex(), h.GetGeneration());
		}
	}

	void GfxDevice::FreeResource(TextureHandle h)
	{
		ZoneScoped;

		if (Texture* t = m_textures.Get(h))
		{
			m_rtvHeap.Free(t->RTVIndex);
			m_dsvHeap.Free(t->DSVIndex);
			m_resourceHeap.Free(t->SRVIndex);
			for (DescriptorIndex uav : t->MipUAVs)
			{
				m_resourceHeap.Free(uav);
			}
		}
	}

	void GfxDevice::FreeResource(BufferHandle h)
	{
		ZoneScoped;

		if (Buffer* b = m_buffers.Get(h))
		{
			m_resourceHeap.Free(b->CBVIndex);
			m_resourceHeap.Free(b->SRVIndex);
			m_resourceHeap.Free(b->UAVIndex);
			if (b->MappedPtr && b->Resource)
				b->Resource->Unmap(0, nullptr);
		}
	}

	std::expected<ComPtr<dx12::PipelineState>, HRESULT> GfxDevice::BuildPipelineState(const PipelineDesc& desc)
	{
		ZoneScoped;

		KOI_ASSERT(!desc.VertexShader.empty(), "PipelineDesc missing vertex shader");
		KOI_ASSERT(!desc.PixelShader.empty() || desc.RenderTargetCount == 0, "PipelineDesc missing pixel shader");  // Depth-only pipelines (shadow maps, depth prepass) have no pixel shader at all
		KOI_ASSERT(desc.RenderTargetCount <= MAX_RENDER_TARGETS, "Too many render targets");
		KOI_ASSERT(desc.RenderTargetCount > 0 || desc.DepthFormat != Format::UNKNOWN, "PipelineDesc has neither render targets nor a depth target");

		// Rasterizer
		auto rasterDesc = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
		rasterDesc.FillMode              = utils::ToD3D12(desc.Rasterizer.FillMode);
		rasterDesc.CullMode              = utils::ToD3D12(desc.Rasterizer.CullMode);
		rasterDesc.FrontCounterClockwise = desc.Rasterizer.FrontCounterClockwise;
		rasterDesc.DepthClipEnable       = desc.Rasterizer.DepthClipEnable;
		rasterDesc.ConservativeRaster    = desc.Rasterizer.ConservativeRaster
			? D3D12_CONSERVATIVE_RASTERIZATION_MODE_ON
			: D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;
		rasterDesc.DepthBias             = desc.Rasterizer.DepthBias;
		rasterDesc.DepthBiasClamp        = desc.Rasterizer.DepthBiasClamp;
		rasterDesc.SlopeScaledDepthBias  = desc.Rasterizer.SlopeScaledDepthBias;

		// Blend state
		auto blendDesc = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
		for (u32 i = 0; i < desc.RenderTargetCount; i++)
		{
			const BlendTargetDesc& src    = desc.BlendTargets[i];
			auto& dst                     = blendDesc.RenderTarget[i];
			dst.BlendEnable               = src.BlendEnable;
			dst.SrcBlend                  = utils::ToD3D12(src.SrcBlend);
			dst.DestBlend                 = utils::ToD3D12(src.DstBlend);
			dst.BlendOp                   = utils::ToD3D12(src.BlendOp);
			dst.SrcBlendAlpha             = utils::ToD3D12(src.SrcBlendAlpha);
			dst.DestBlendAlpha            = utils::ToD3D12(src.DstBlendAlpha);
			dst.BlendOpAlpha              = utils::ToD3D12(src.BlendOpAlpha);
			dst.RenderTargetWriteMask     = src.WriteMask;
		}

		// Depth-stencil
		auto depthDesc = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
		depthDesc.DepthEnable              = desc.DepthStencil.DepthEnable;
		depthDesc.DepthWriteMask           = desc.DepthStencil.DepthWrite
			? D3D12_DEPTH_WRITE_MASK_ALL
			: D3D12_DEPTH_WRITE_MASK_ZERO;
		depthDesc.DepthFunc                = utils::ToD3D12(desc.DepthStencil.DepthFunc);
		depthDesc.StencilEnable            = desc.DepthStencil.StencilEnable;

		// Vertices are pulled bindlessly, so no input layout
		struct GraphicsStream
		{
			CD3DX12_PIPELINE_STATE_STREAM_ROOT_SIGNATURE         RootSignature;
			CD3DX12_PIPELINE_STATE_STREAM_PRIMITIVE_TOPOLOGY     TopologyType;
			CD3DX12_PIPELINE_STATE_STREAM_VS                     VS;
			CD3DX12_PIPELINE_STATE_STREAM_PS                     PS;
			CD3DX12_PIPELINE_STATE_STREAM_RASTERIZER             Rasterizer;
			CD3DX12_PIPELINE_STATE_STREAM_BLEND_DESC             Blend;
			CD3DX12_PIPELINE_STATE_STREAM_DEPTH_STENCIL          DepthStencil;
			CD3DX12_PIPELINE_STATE_STREAM_DEPTH_STENCIL_FORMAT   DepthFormat;
			CD3DX12_PIPELINE_STATE_STREAM_RENDER_TARGET_FORMATS  RenderTargetFormats;
			CD3DX12_PIPELINE_STATE_STREAM_SAMPLE_DESC            SampleDesc;
		};

		D3D12_RT_FORMAT_ARRAY rtFormats{ .NumRenderTargets = desc.RenderTargetCount };
		for (u32 i = 0; i < desc.RenderTargetCount; i++)
		{
			rtFormats.RTFormats[i] = utils::ToDXGIFormat(desc.RenderTargetFormats[i]);
		}

		const auto bytecode = [](std::span<const byte> code) { return D3D12_SHADER_BYTECODE{ code.data(), code.size() }; };

		GraphicsStream stream
		{
			.RootSignature       = m_rootSignature.Get(),
			.TopologyType        = utils::ToD3D12Type(desc.Topology),
			.VS                  = bytecode(desc.VertexShader),
			.PS                  = bytecode(desc.PixelShader),
			.Rasterizer          = rasterDesc,
			.Blend               = blendDesc,
			.DepthStencil        = depthDesc,
			.DepthFormat         = utils::ToDXGIFormat(desc.DepthFormat),
			.RenderTargetFormats = rtFormats,
			.SampleDesc          = DXGI_SAMPLE_DESC{ desc.SampleCount, 0 },
		};

		return CreateFromStream({ sizeof(stream), &stream }, desc.DebugName);
	}

	std::expected<ComPtr<dx12::PipelineState>, HRESULT> GfxDevice::BuildPipelineState(const ComputePipelineDesc& desc)
	{
		ZoneScoped;
		KOI_ASSERT(!desc.ComputeShader.empty(), "ComputePipelineDesc missing compute shader");

		struct ComputeStream
		{
			CD3DX12_PIPELINE_STATE_STREAM_ROOT_SIGNATURE RootSignature;
			CD3DX12_PIPELINE_STATE_STREAM_CS             CS;
		};

		ComputeStream stream
		{
			.RootSignature = m_rootSignature.Get(),
			.CS            = D3D12_SHADER_BYTECODE{ desc.ComputeShader.data(), desc.ComputeShader.size() },
		};

		return CreateFromStream({ sizeof(stream), &stream }, desc.DebugName);
	}

	std::expected<ComPtr<dx12::PipelineState>, HRESULT> GfxDevice::CreateFromStream(const D3D12_PIPELINE_STATE_STREAM_DESC& stream, std::string_view name)
	{
		ComPtr<dx12::PipelineState> pso;
		if (const HRESULT hr = m_device->CreatePipelineState(&stream, IID_PPV_ARGS(&pso)); FAILED(hr))
		{
			KOI_LOG(RHI, Error, "CreatePipelineState failed for '{}' (0x{:08X})", name, static_cast<u32>(hr));
			return std::unexpected(hr);
		}

		if (!name.empty())
		{
			const std::wstring wname = utils::ToWide(std::string(name));
			pso->SetName(wname.c_str());
		}

		return pso;
	}

	PipelineHandle GfxDevice::CreatePipeline(const PipelineDesc& desc)
	{
		auto pso = BuildPipelineState(desc);
		if (!pso)
			return {};

		KOI_LOG(RHI, Trace, "Created pipeline: {}", desc.DebugName.empty() ? "<unnamed>" : desc.DebugName);
		return m_pipelines.Emplace(Pipeline{ .Pso = std::move(*pso), .Topology = desc.Topology });
	}

	PipelineHandle GfxDevice::CreatePipeline(const ComputePipelineDesc& desc)
	{
		auto pso = BuildPipelineState(desc);
		if (!pso)
			return {};

		KOI_LOG(RHI, Trace, "Created compute pipeline: {}", desc.DebugName.empty() ? "<unnamed>" : desc.DebugName);
		return m_pipelines.Emplace(Pipeline{ .Pso = std::move(*pso), .IsCompute = true });
	}

	bool GfxDevice::RecreatePipeline(PipelineHandle h, const PipelineDesc& desc)
	{
		if (!m_pipelines.Get(h))  // Handle is invalid
			return false;

		// Rebuild pipeline
		auto pso = BuildPipelineState(desc);
		if (!pso)
			return false;

		// Overwrite old pipeline
		Pipeline* pipeline = m_pipelines.Get(h);  KOI_ASSERT(pipeline);
		pipeline->Pso      = std::move(*pso);
		pipeline->Topology = desc.Topology;

		KOI_LOG(RHI, Trace, "Recreated pipeline: {}", desc.DebugName.empty() ? "<unnamed>" : desc.DebugName);
		return true;
	}

	bool GfxDevice::RecreatePipeline(PipelineHandle h, const ComputePipelineDesc& desc)
	{
		if (!m_pipelines.Get(h))
			return false;

		auto pso = BuildPipelineState(desc);
		if (!pso)
			return false;

		m_pipelines.Get(h)->Pso = std::move(*pso);
		KOI_LOG(RHI, Trace, "Recreated compute pipeline: {}", desc.DebugName.empty() ? "<unnamed>" : desc.DebugName);
		return true;
	}

	DescriptorIndex GfxDevice::CreateSampler(const D3D12_SAMPLER_DESC& desc)
	{
		ZoneScoped;

		const DescriptorIndex index = m_samplerHeap.Allocate();
		m_device->CreateSampler(&desc, m_samplerHeap.CpuHandle(index));
		return index;
	}

	void GfxDevice::CreateRootSignature()
	{
		ZoneScoped;

		KOI_LOG(RHI, Debug, "Creating bindless root signature");

		const D3D_ROOT_SIGNATURE_VERSION rootSignatureVersion = g_featureSupport.HighestRootSignatureVersion();
		if (rootSignatureVersion < D3D_ROOT_SIGNATURE_VERSION_1_1)
		{
			throw std::runtime_error("Bindless needs root signature version 1.1 or higher");
		}

		std::array<CD3DX12_ROOT_PARAMETER1, 2> rootParams;
		rootParams[ROOT_SLOT_CONSTANTS].InitAsConstants(MAX_PUSH_CONSTANT_U32S, 0, 0, D3D12_SHADER_VISIBILITY_ALL);
		rootParams[ROOT_SLOT_VIEW].InitAsConstantBufferView(1, 0, D3D12_ROOT_DESCRIPTOR_FLAG_DATA_STATIC_WHILE_SET_AT_EXECUTE, D3D12_SHADER_VISIBILITY_ALL);

		const auto staticSampler = [](u32 reg, D3D12_FILTER filter, D3D12_TEXTURE_ADDRESS_MODE u, D3D12_TEXTURE_ADDRESS_MODE v)
		{
			return CD3DX12_STATIC_SAMPLER_DESC(reg, filter, u, v, v);
		};

		constexpr auto kWrap  = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
		constexpr auto kClamp = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;

		// Registers must match Shaders/Common.hlsli
		std::array staticSamplers =
		{
			staticSampler(0, D3D12_FILTER_MIN_MAG_MIP_POINT,  kClamp, kClamp),
			staticSampler(1, D3D12_FILTER_MIN_MAG_MIP_LINEAR, kClamp, kClamp),
			staticSampler(2, D3D12_FILTER_MIN_MAG_MIP_LINEAR, kWrap,  kWrap),
			staticSampler(3, D3D12_FILTER_ANISOTROPIC,        kWrap,  kWrap),
			staticSampler(4, D3D12_FILTER_MIN_MAG_MIP_LINEAR, kWrap,  kClamp),
			CD3DX12_STATIC_SAMPLER_DESC(5, D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT,
				D3D12_TEXTURE_ADDRESS_MODE_BORDER, D3D12_TEXTURE_ADDRESS_MODE_BORDER, D3D12_TEXTURE_ADDRESS_MODE_BORDER,
				0.0f, 16, D3D12_COMPARISON_FUNC_LESS_EQUAL, D3D12_STATIC_BORDER_COLOR_OPAQUE_WHITE),
		};

		auto desc = CD3DX12_VERSIONED_ROOT_SIGNATURE_DESC();
		desc.Init_1_1(
			static_cast<u32>(rootParams.size()), rootParams.data(),
			static_cast<u32>(staticSamplers.size()), staticSamplers.data(),
			D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT |
			D3D12_ROOT_SIGNATURE_FLAG_CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED  |  // For bindless
			D3D12_ROOT_SIGNATURE_FLAG_SAMPLER_HEAP_DIRECTLY_INDEXED			// For bindless
		);

		ComPtr<ID3DBlob> blob, error;
		HRESULT hr = ::D3DX12SerializeVersionedRootSignature(&desc, rootSignatureVersion, &blob, &error);
		if (FAILED(hr) && error)
		{
			KOI_LOG(RHI, Error, "Failed to serialize bindless root signature: {}",
				static_cast<const char*>(error->GetBufferPointer()));
		}
		DX_CHECK(hr);

		DX_CHECK(m_device->CreateRootSignature(
			0, blob->GetBufferPointer(), blob->GetBufferSize(),
			IID_PPV_ARGS(&m_rootSignature)));

		m_rootSignature->SetName(L"Bindless Root Signature");
	}

	void GfxDevice::CreateFactory(bool enableDebug)
	{
		ZoneScoped;

		KOI_LOG(RHI, Debug, "Creating D3D12 factory");
		u32 flags = 0;

		if (enableDebug)
		{
			ComPtr<ID3D12Debug> debugCtl;
			if (SUCCEEDED(::D3D12GetDebugInterface(IID_PPV_ARGS(&debugCtl))))
			{
				debugCtl->EnableDebugLayer();
				KOI_LOG(RHI, Info, "D3D12 debug layer enabled");

				if (m_desc.EnableGPUValidation)
				{
					ComPtr<ID3D12Debug1> debug1;
					if (SUCCEEDED(debugCtl.As(&debug1)))
					{
						debug1->SetEnableGPUBasedValidation(TRUE);
						KOI_LOG(RHI, Info, "D3D12 GPU-based validation enabled");
					}
				}
			}
			else
			{
				KOI_LOG(RHI, Warn, "D3D12 debug layer not available (install the Graphics Tools optional feature)");
			}

			ComPtr<IDXGIInfoQueue> dxgiInfoQueue;
			if (SUCCEEDED(::DXGIGetDebugInterface1(0, IID_PPV_ARGS(&dxgiInfoQueue))))
			{
				flags = DXGI_CREATE_FACTORY_DEBUG;
				const BOOL brk = ::IsDebuggerPresent();
				dxgiInfoQueue->SetBreakOnSeverity(DXGI_DEBUG_ALL, DXGI_INFO_QUEUE_MESSAGE_SEVERITY_ERROR, brk);
				dxgiInfoQueue->SetBreakOnSeverity(DXGI_DEBUG_ALL, DXGI_INFO_QUEUE_MESSAGE_SEVERITY_CORRUPTION, brk);

				DXGI_INFO_QUEUE_MESSAGE_ID hide[] = { 80 /* swapchain output not controlled */ };
				DXGI_INFO_QUEUE_FILTER filter{};
				filter.DenyList.NumIDs = static_cast<UINT>(std::size(hide));
				filter.DenyList.pIDList = hide;
				dxgiInfoQueue->AddStorageFilterEntries(DXGI_DEBUG_DXGI, &filter);
			}
		}

		DX_CHECK(::CreateDXGIFactory2(flags, IID_PPV_ARGS(&m_dxgiFactory)));

		// Tearing support
		BOOL allowTearing = FALSE;
		ComPtr<IDXGIFactory5> factory5;
		if (SUCCEEDED(m_dxgiFactory.As(&factory5)))
		{
			if (FAILED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING,
				&allowTearing, sizeof(allowTearing))))
			{
				allowTearing = FALSE;
			}
		}
		m_supportsTearing = (allowTearing == TRUE);
		if (!m_supportsTearing)
		{
			KOI_LOG(RHI, Debug, "Variable refresh rate / tearing not supported");
		}
	}

	void GfxDevice::PickAdapter()
	{
		ZoneScoped;

		KOI_LOG(RHI, Debug, "Selecting D3D12 adapter");
		static constexpr D3D_FEATURE_LEVEL MIN_FEATURE_LEVEL = D3D_FEATURE_LEVEL_11_0;

		ComPtr<IDXGIAdapter1> adapter;
		for (u32 i = 0;
			SUCCEEDED(m_dxgiFactory->EnumAdapterByGpuPreference(
				i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
				IID_PPV_ARGS(adapter.ReleaseAndGetAddressOf())));
			++i)
		{
			DXGI_ADAPTER_DESC1 desc{};
			DX_CHECK(adapter->GetDesc1(&desc));

			if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;

			if (SUCCEEDED(::D3D12CreateDevice(adapter.Get(), MIN_FEATURE_LEVEL,
				__uuidof(ID3D12Device), nullptr)))
			{
				const std::string name = utils::FromWide(desc.Description);
				KOI_LOG(RHI, Debug, "D3D12 Adapter selected: VID:{:04X} PID:{:04X} - {}",
					desc.VendorId, desc.DeviceId, name);
				break;
			}
		}

		// No hardware GPU
		if (!adapter)
		{
			if (FAILED(m_dxgiFactory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))))
			{
				throw std::runtime_error("No D3D12-capable adapter found");
			}
			KOI_LOG(RHI, Warn, "No hardware D3D12 adapter; using WARP");
		}
		DX_CHECK(adapter.As(&m_adapter));
	}

	void GfxDevice::CreateDevice()
	{
		ZoneScoped;

		ComPtr<ID3D12DeviceRemovedExtendedDataSettings2> dredSettings;
		if (SUCCEEDED(::D3D12GetDebugInterface(IID_PPV_ARGS(&dredSettings))))
		{
			dredSettings->SetAutoBreadcrumbsEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
			dredSettings->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
			dredSettings->SetBreadcrumbContextEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
		}
		else
		{
			KOI_LOG(RHI, Debug, "DRED unavailable; device-removed reports won't have breadcrumbs");
		}

		KOI_LOG(RHI, Debug, "Creating D3D12 device");
		static constexpr D3D_FEATURE_LEVEL MIN_FEATURE_LEVEL = D3D_FEATURE_LEVEL_11_0;
		DX_CHECK(::D3D12CreateDevice(m_adapter.Get(), MIN_FEATURE_LEVEL, IID_PPV_ARGS(&m_device)));
		m_device->SetName(L"Koi GfxDevice");
		g_device = m_device.Get();

		ComPtr<ID3D12InfoQueue> infoQueue;
		if (m_desc.EnableDebugLayer && SUCCEEDED(m_device.As(&infoQueue)))
		{
			const BOOL brk = ::IsDebuggerPresent();
			infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, brk);
			infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, brk);

			D3D12_MESSAGE_ID hide[] =
			{
				D3D12_MESSAGE_ID_MAP_INVALID_NULLRANGE,
				D3D12_MESSAGE_ID_UNMAP_INVALID_NULLRANGE,
				D3D12_MESSAGE_ID_EXECUTECOMMANDLISTS_WRONGSWAPCHAINBUFFERREFERENCE,
				D3D12_MESSAGE_ID_RESOURCE_BARRIER_MISMATCHING_COMMAND_LIST_TYPE,
			};
			D3D12_INFO_QUEUE_FILTER filter{};
			filter.DenyList.NumIDs = static_cast<UINT>(std::size(hide));
			filter.DenyList.pIDList = hide;
			infoQueue->AddStorageFilterEntries(&filter);

			// Muted so the logger's own debug sink doesn't print every message twice
			ComPtr<dx12::InfoQueue> infoQueue1;
			DWORD cookie = 0;
			if (SUCCEEDED(infoQueue.As(&infoQueue1))
				&& SUCCEEDED(infoQueue1->RegisterMessageCallback(OnD3D12Message, D3D12_MESSAGE_CALLBACK_FLAG_NONE, nullptr, &cookie)))
			{
				infoQueue->SetMuteDebugOutput(TRUE);
			}
			else
			{
				KOI_LOG(RHI, Warn, "ID3D12InfoQueue1 unavailable; D3D12 messages go to the debugger output only");
			}
		}

		g_featureSupport.Init(m_device.Get());
	}

	void GfxDevice::CreateQueues()
	{
		ZoneScoped;

		KOI_LOG(RHI, Debug, "Creating D3D12 queues");
		D3D12_COMMAND_QUEUE_DESC desc
		{
			.Type = D3D12_COMMAND_LIST_TYPE_DIRECT,
			.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE
		};
		DX_CHECK(m_device->CreateCommandQueue(&desc, IID_PPV_ARGS(&m_graphicsQueue)));
		m_graphicsQueue->SetName(L"Koi Graphics Queue");

		// Owns a timestamp query heap + readback buffer; only DIRECT/COMPUTE queues can carry
		// timestamps, so the copy queue in UploadContext is deliberately left uninstrumented
		m_gpuProfilerCtx = TracyD3D12Context(m_device.Get(), m_graphicsQueue.Get());
		TracyD3D12ContextName(m_gpuProfilerCtx, "Graphics", 8);

		m_gpuTimers.Init(m_device.Get(), m_graphicsQueue.Get());
	}

	void GfxDevice::CreateFences()
	{
		ZoneScoped;

		KOI_LOG(RHI, Debug, "Creating D3D12 fences");
		DX_CHECK(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_frameFence)));
		m_frameFence->SetName(L"Koi Frame Fence");

		m_fenceEvent = ::CreateEventW(nullptr, FALSE, FALSE, nullptr);
		if (!m_fenceEvent)
		{
			throw std::runtime_error("Failed to create the frame fence event");
		}
	}

	void GfxDevice::CreateHeaps()
	{
		ZoneScoped;

		KOI_LOG(RHI, Debug, "Creating D3D12 heaps");

		constexpr u32 rtvHeapSize      = 256;
		constexpr u32 dsvHeapSize      = 64;
		constexpr u32 resourceHeapSize = 16384;
		constexpr u32 samplerHeapSize  = 128;

		auto dev = m_device.Get();

		m_rtvHeap.Init(dev, D3D12_DESCRIPTOR_HEAP_TYPE_RTV, rtvHeapSize, false);
		m_dsvHeap.Init(dev, D3D12_DESCRIPTOR_HEAP_TYPE_DSV, dsvHeapSize, false);
		m_resourceHeap.Init(dev, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, resourceHeapSize, true);
		m_samplerHeap.Init(dev, D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, samplerHeapSize, true);

		KOI_LOG(RHI, Debug, "Descriptor heaps: RTV={} DSV={} CBV/SRV/UAV={} Sampler={}",
			rtvHeapSize, dsvHeapSize, resourceHeapSize, samplerHeapSize);
	}

	void GfxDevice::FlushDeferredDeletions(u64 completedFence)
	{
		ZoneScoped;

		while (!m_deletionQueue.empty())
		{
			const PendingDeletion& p = m_deletionQueue.front();
			if (p.FenceValue > completedFence)
				break;

			std::visit(Match
			{
				[this](TextureHandle h)
				{
					// IsSwapChainImage: we must NOT release the ComPtr here - swapchain owns it.
					// The pool erase below will drop the ref, but since the swapchain also holds
					// one it stays alive.
					FreeResource(h);
					LOG_HANDLE_TRACE("Texture resource deleted (Handle: idx={}, gen={})", h);
					m_textures.Erase(h);
				},
				[this](BufferHandle h)
				{
					FreeResource(h);
					LOG_HANDLE_TRACE("Buffer resource deleted (Handle: idx={}, gen={})", h);
					m_buffers.Erase(h);
				},
				[this](PipelineHandle h)
				{
					LOG_HANDLE_TRACE("Pipeline resource deleted (Handle: idx={}, gen={})", h);
					m_pipelines.Erase(h);
				},
			}, p.Handle);
			m_deletionQueue.pop();
		}
	}
}
