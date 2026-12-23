#pragma once
#include "Koi/Engine/Core/EnumFlags.h"
#include "Koi/Engine/Core/Handle.h"
#include "Koi/Engine/Core/Macros.h"
#include "Koi/Engine/RHI/Format.h"
#include <array>
#include <optional>
#include <string_view>

namespace koi
{
	static constexpr u32 FRAMES_IN_FLIGHT       = 3;  // also the swapchain buffer count: each frame waits on its back buffer's fence
	static constexpr u32 MAX_RENDER_TARGETS     = 8;  // D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT
	static constexpr u32 MAX_PUSH_CONSTANT_U32S = 32;
	static constexpr u32 MAX_TEXTURE_MIPS       = 15;  // 16384², D3D12_REQ_MIP_LEVELS

	static constexpr u32 ROOT_SLOT_CONSTANTS = 0;  // b0
	static constexpr u32 ROOT_SLOT_VIEW      = 1;  // b1
	static constexpr u32 ROOT_SLOT_BUFFERS   = 2;  // u0 and up, one slot each

	static constexpr u32 MAX_BOUND_BUFFERS = 4;

	enum class GraphicsApi : u8 { D3D12, Vulkan };

	namespace utils
	{
		[[nodiscard]] constexpr std::string_view ToString(GraphicsApi api)
		{
			switch (api)
			{
			case GraphicsApi::D3D12:  return "d3d12";
			case GraphicsApi::Vulkan: return "vulkan";
			default:                  return "<?>";
			}
		}

		[[nodiscard]] constexpr std::optional<GraphicsApi> GraphicsApiFromString(std::string_view name)
		{
			for (const GraphicsApi api : { GraphicsApi::D3D12, GraphicsApi::Vulkan })
			{
				if (ToString(api) == name) return api;
			}
			return std::nullopt;
		}
	}

	template <typename T>
	using FrameArray = std::array<T, FRAMES_IN_FLIGHT>;

	struct Texture;
	struct Buffer;
	struct Pipeline;
	struct Shader;

	using TextureHandle  = Handle<Texture>;
	using BufferHandle   = Handle<Buffer>;
	using PipelineHandle = Handle<Pipeline>;

	using DescriptorIndex = u32;
	inline constexpr DescriptorIndex INVALID_DESCRIPTOR = ~0u;

	enum class TextureUsage : u32
	{
		None         = 0,
		ShaderRead   = KOI_BIT(0),
		ShaderWrite  = KOI_BIT(1),
		RenderTarget = KOI_BIT(2),
		DepthStencil = KOI_BIT(3),
		Present      = KOI_BIT(4),
	};
	using TextureUsageFlag = EnumFlag<TextureUsage>;

	enum class BufferUsage : u32
	{
		None       = 0,
		Vertex     = KOI_BIT(0),
		Index      = KOI_BIT(1),
		Constant   = KOI_BIT(2),
		Storage    = KOI_BIT(3),
		Indirect   = KOI_BIT(4),
		CopySource = KOI_BIT(5),
		CopyDest   = KOI_BIT(6),
	};
	using BufferUsageFlag = EnumFlag<BufferUsage>;

	enum class MemoryUsage : u8
	{
		GpuOnly,     // DEFAULT heap
		CpuToGpu,    // UPLOAD heap (dynamic / per-frame data)
		GpuToCpu,    // READBACK heap
	};

	enum class CommandQueueType : u8 { Graphics, Compute, Copy };

	enum class ResourceState : u8
	{
		Common,
		Present,
		RenderTarget,
		DepthWrite,
		ShaderRead,   // any stage
		ShaderWrite,
		CopySource,
		CopyDest,
		GenericRead,  // CpuToGpu buffers stay in this one
	};

	enum class FillMode : u8
	{
		Solid,
		Wireframe
	};
	enum class CullMode : u8
	{
		None,
		Front,
		Back
	};

	enum class CompareOp : u8
	{
		Never,
		Less,
		Equal,
		LessEqual,
		Greater,
		NotEqual,
		GreaterEqual,
		Always
	};

	enum class BlendOperation : u8
	{
		Add,
		Subtract,
		ReverseSubtract,
		Min,
		Max
	};

	enum class PrimitiveTopology : u8
	{
		PointList,
		LineList,
		LineStrip,
		TriangleList,
		TriangleStrip
	};

	enum class BlendFactor : u8
	{
		Zero,
		One,
		SrcColor,
		InvSrcColor,
		SrcAlpha,
		InvSrcAlpha,
		DstColor,
		InvDstColor,
		DstAlpha,
		InvDstAlpha,
	};

	enum class ShaderType
	{
		Unknown = -1,
		Vertex,
		Hull,
		Domain,
		Geometry,
		Pixel,
		Compute,

		MAX_COUNT
	};

	// Read from the shader's reflection data
	struct ShaderInfo
	{
		std::array<u32, 3> ThreadGroup{};  // [numthreads], compute only
	};

	struct TextureDesc
	{
		u32 Width              = 1;
		u32 Height             = 1;
		u32 DepthOrArray       = 1;
		u32 MipLevels          = 1;
		u32 SampleCount        = 1;
		Format Format          = Format::R8G8B8A8_UNORM;
		TextureUsageFlag Usage = TextureUsage::ShaderRead;
		bool Cube              = false;  // DepthOrArray = 6, SRV is a TextureCube
		std::string_view DebugName;
	};

	struct BufferDesc
	{
		u64 Size              = 0;
		u32 Stride            = 0;     // Element stride for structured/vertex buffers
		BufferUsageFlag Usage = BufferUsage::None;
		MemoryUsage Memory    = MemoryUsage::GpuOnly;
		std::string_view DebugName;
	};

	// Where one mip of one array slice sits in a block of upload data. Also stored as-is in .ktex files
	struct TextureSubresourceLayout
	{
		u64 Offset   = 0;
		u32 RowPitch = 0;
		u32 NumRows  = 0;  // block rows for compressed formats
		u32 RowBytes = 0;  // the meaningful part of each row, the rest is padding
		u32 Reserved = 0;
	};
	static_assert(sizeof(TextureSubresourceLayout) == 24);
}
KOI_ENABLE_ENUM_FLAGS(koi::TextureUsage);
KOI_ENABLE_ENUM_FLAGS(koi::BufferUsage);
