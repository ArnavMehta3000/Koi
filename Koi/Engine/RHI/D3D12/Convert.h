#pragma once
#include "Koi/Engine/RHI/D3D12/Common.h"
#include "Koi/Engine/RHI/Types.h"
#include <utility>

namespace koi::utils
{
	[[nodiscard]] constexpr D3D12_COMMAND_LIST_TYPE ToD3D12(CommandQueueType type)
	{
		switch (type)
		{
			case CommandQueueType::Graphics: return D3D12_COMMAND_LIST_TYPE_DIRECT;
			case CommandQueueType::Compute:  return D3D12_COMMAND_LIST_TYPE_COMPUTE;
			case CommandQueueType::Copy:     return D3D12_COMMAND_LIST_TYPE_COPY;
		}
		std::unreachable();
	}

	// Common and Present are the same D3D12 state
	[[nodiscard]] constexpr D3D12_RESOURCE_STATES ToD3D12(ResourceState state)
	{
		switch (state)
		{
			case ResourceState::Common:       return D3D12_RESOURCE_STATE_COMMON;
			case ResourceState::Present:      return D3D12_RESOURCE_STATE_PRESENT;
			case ResourceState::RenderTarget: return D3D12_RESOURCE_STATE_RENDER_TARGET;
			case ResourceState::DepthWrite:   return D3D12_RESOURCE_STATE_DEPTH_WRITE;
			case ResourceState::ShaderRead:   return D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE;
			case ResourceState::ShaderWrite:  return D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
			case ResourceState::CopySource:   return D3D12_RESOURCE_STATE_COPY_SOURCE;
			case ResourceState::CopyDest:     return D3D12_RESOURCE_STATE_COPY_DEST;
			case ResourceState::GenericRead:  return D3D12_RESOURCE_STATE_GENERIC_READ;
		}
		std::unreachable();
	}

	[[nodiscard]] constexpr D3D12_RESOURCE_STATES ToD3D12Buffer(ResourceState state)
	{
		return ToD3D12(state == ResourceState::ShaderRead ? ResourceState::ShaderWrite : state);
	}

	[[nodiscard]] constexpr D3D12_FILL_MODE ToD3D12(FillMode mode)
	{
		return mode == FillMode::Wireframe ? D3D12_FILL_MODE_WIREFRAME : D3D12_FILL_MODE_SOLID;
	}

	[[nodiscard]] constexpr D3D12_CULL_MODE ToD3D12(CullMode mode)
	{
		switch (mode)
		{
			case CullMode::None:  return D3D12_CULL_MODE_NONE;
			case CullMode::Front: return D3D12_CULL_MODE_FRONT;
			case CullMode::Back:  return D3D12_CULL_MODE_BACK;
		}
		std::unreachable();
	}

	[[nodiscard]] constexpr D3D12_COMPARISON_FUNC ToD3D12(CompareOp op)
	{
		switch (op)
		{
			case CompareOp::Never:        return D3D12_COMPARISON_FUNC_NEVER;
			case CompareOp::Less:         return D3D12_COMPARISON_FUNC_LESS;
			case CompareOp::Equal:        return D3D12_COMPARISON_FUNC_EQUAL;
			case CompareOp::LessEqual:    return D3D12_COMPARISON_FUNC_LESS_EQUAL;
			case CompareOp::Greater:      return D3D12_COMPARISON_FUNC_GREATER;
			case CompareOp::NotEqual:     return D3D12_COMPARISON_FUNC_NOT_EQUAL;
			case CompareOp::GreaterEqual: return D3D12_COMPARISON_FUNC_GREATER_EQUAL;
			case CompareOp::Always:       return D3D12_COMPARISON_FUNC_ALWAYS;
		}
		std::unreachable();
	}

	[[nodiscard]] constexpr D3D12_BLEND_OP ToD3D12(BlendOperation op)
	{
		switch (op)
		{
			case BlendOperation::Add:             return D3D12_BLEND_OP_ADD;
			case BlendOperation::Subtract:        return D3D12_BLEND_OP_SUBTRACT;
			case BlendOperation::ReverseSubtract: return D3D12_BLEND_OP_REV_SUBTRACT;
			case BlendOperation::Min:             return D3D12_BLEND_OP_MIN;
			case BlendOperation::Max:             return D3D12_BLEND_OP_MAX;
		}
		std::unreachable();
	}

	[[nodiscard]] constexpr D3D12_BLEND ToD3D12(BlendFactor factor)
	{
		switch (factor)
		{
			case BlendFactor::Zero:        return D3D12_BLEND_ZERO;
			case BlendFactor::One:         return D3D12_BLEND_ONE;
			case BlendFactor::SrcColor:    return D3D12_BLEND_SRC_COLOR;
			case BlendFactor::InvSrcColor: return D3D12_BLEND_INV_SRC_COLOR;
			case BlendFactor::SrcAlpha:    return D3D12_BLEND_SRC_ALPHA;
			case BlendFactor::InvSrcAlpha: return D3D12_BLEND_INV_SRC_ALPHA;
			case BlendFactor::DstColor:    return D3D12_BLEND_DEST_COLOR;
			case BlendFactor::InvDstColor: return D3D12_BLEND_INV_DEST_COLOR;
			case BlendFactor::DstAlpha:    return D3D12_BLEND_DEST_ALPHA;
			case BlendFactor::InvDstAlpha: return D3D12_BLEND_INV_DEST_ALPHA;
		}
		std::unreachable();
	}

	[[nodiscard]] constexpr D3D_PRIMITIVE_TOPOLOGY ToD3D12(PrimitiveTopology topology)
	{
		switch (topology)
		{
			case PrimitiveTopology::PointList:     return D3D_PRIMITIVE_TOPOLOGY_POINTLIST;
			case PrimitiveTopology::LineList:      return D3D_PRIMITIVE_TOPOLOGY_LINELIST;
			case PrimitiveTopology::LineStrip:     return D3D_PRIMITIVE_TOPOLOGY_LINESTRIP;
			case PrimitiveTopology::TriangleList:  return D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
			case PrimitiveTopology::TriangleStrip: return D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
		}
		std::unreachable();
	}

	[[nodiscard]] constexpr D3D12_PRIMITIVE_TOPOLOGY_TYPE ToD3D12Type(PrimitiveTopology topology)
	{
		switch (topology)
		{
			case PrimitiveTopology::PointList:     return D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT;
			case PrimitiveTopology::LineList:
			case PrimitiveTopology::LineStrip:     return D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
			case PrimitiveTopology::TriangleList:
			case PrimitiveTopology::TriangleStrip: return D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		}
		std::unreachable();
	}
}
