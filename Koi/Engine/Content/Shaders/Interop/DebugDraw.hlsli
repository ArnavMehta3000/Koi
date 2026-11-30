#ifndef _KOI_INTEROP_DEBUG_DRAW_HLSLI_
#define _KOI_INTEROP_DEBUG_DRAW_HLSLI_
#include "Interop.hlsli"

KOI_INTEROP_BEGIN

struct DebugVertex
{
	Vector3 Position;
	u32     Color;  // RGBA8, low byte is red
};
KOI_CHECK_SIZE(DebugVertex, 16);

// Root constants for the debug line pass
struct DebugDrawRootConstants
{
	Matrix          ViewProjection;
	DescriptorIndex VertexBufferIndex;  // StructuredBuffer<DebugVertex>
};
KOI_CHECK_SIZE(DebugDrawRootConstants, 68);

KOI_INTEROP_END

#endif
