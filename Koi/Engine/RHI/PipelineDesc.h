#pragma once
#include "Koi/Engine/Core/Reflect.h"
#include "Koi/Engine/RHI/Types.h"
#include <span>

namespace koi
{
	// State presets mirror DirectXTK's CommonStates from D3D11

	struct RasterizerDesc
	{
		FillMode FillMode              = FillMode::Solid;
		CullMode CullMode              = CullMode::Back;
		bool     FrontCounterClockwise = true;  // SimpleMath is right-handed
		bool     DepthClipEnable       = true;
		bool     ConservativeRaster    = false;
		i32      DepthBias             = 0;
		f32      DepthBiasClamp        = 0.0f;
		f32      SlopeScaledDepthBias  = 0.0f;

		[[nodiscard]] static constexpr RasterizerDesc CullBack()  { return {}; }
		[[nodiscard]] static constexpr RasterizerDesc CullNone()  { return { .CullMode = CullMode::None }; }
		[[nodiscard]] static constexpr RasterizerDesc Wireframe() { return { .FillMode = FillMode::Wireframe, .CullMode = CullMode::None }; }

		bool operator==(const RasterizerDesc&) const = default;

		KOI_REFLECT(RasterizerDesc, FillMode, CullMode, FrontCounterClockwise, DepthClipEnable, ConservativeRaster, DepthBias, DepthBiasClamp, SlopeScaledDepthBias);
	};

	struct BlendTargetDesc
	{
		bool           BlendEnable   = false;
		BlendFactor    SrcBlend      = BlendFactor::One;
		BlendFactor    DstBlend      = BlendFactor::Zero;
		BlendOperation BlendOp       = BlendOperation::Add;
		BlendFactor    SrcBlendAlpha = BlendFactor::One;
		BlendFactor    DstBlendAlpha = BlendFactor::Zero;
		BlendOperation BlendOpAlpha  = BlendOperation::Add;
		u8             WriteMask     = 0xF;  // one bit per channel, red first

		[[nodiscard]] static constexpr BlendTargetDesc Opaque()     { return {}; }
		[[nodiscard]] static constexpr BlendTargetDesc AlphaBlend() { return { .BlendEnable = true, .SrcBlend = BlendFactor::SrcAlpha, .DstBlend = BlendFactor::InvSrcAlpha, .DstBlendAlpha = BlendFactor::InvSrcAlpha }; }
		[[nodiscard]] static constexpr BlendTargetDesc Additive()   { return { .BlendEnable = true, .SrcBlend = BlendFactor::One, .DstBlend = BlendFactor::One }; }

		bool operator==(const BlendTargetDesc&) const = default;

		KOI_REFLECT(BlendTargetDesc, BlendEnable, SrcBlend, DstBlend, BlendOp, SrcBlendAlpha, DstBlendAlpha, BlendOpAlpha, WriteMask);
	};

	struct DepthStencilDesc
	{
		bool      DepthEnable   = true;
		bool      DepthWrite    = true;
		CompareOp DepthFunc     = CompareOp::Less;
		bool      StencilEnable = false;

		[[nodiscard]] static constexpr DepthStencilDesc Default() { return {}; }
		[[nodiscard]] static constexpr DepthStencilDesc Read()    { return { .DepthWrite = false, .DepthFunc = CompareOp::LessEqual }; }
		[[nodiscard]] static constexpr DepthStencilDesc None()    { return { .DepthEnable = false, .DepthWrite = false }; }

		bool operator==(const DepthStencilDesc&) const = default;

		KOI_REFLECT(DepthStencilDesc, DepthEnable, DepthWrite, DepthFunc, StencilEnable);
	};

	struct PipelineDesc
	{
		std::span<const byte> VertexShader;
		std::span<const byte> PixelShader;

		RasterizerDesc   Rasterizer{};
		BlendTargetDesc  BlendTargets[MAX_RENDER_TARGETS]{};
		DepthStencilDesc DepthStencil{};

		Format RenderTargetFormats[MAX_RENDER_TARGETS]{};
		u32    RenderTargetCount = 0;
		Format DepthFormat       = Format::UNKNOWN;

		PrimitiveTopology Topology    = PrimitiveTopology::TriangleList;
		u32               SampleCount = 1;
		std::string_view  DebugName;
	};

	struct ComputePipelineDesc
	{
		std::span<const byte> ComputeShader;
		std::string_view      DebugName;
	};
}
