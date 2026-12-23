#ifndef _SHADOW_VS_HLSL_
#define _SHADOW_VS_HLSL_

#include "MeshShaderCommon.hlsl"

// Opaque casters have no pixel shader. Masked ones need the UV for ShadowMaskedPS
struct VSOutput
{
	float4 Position : SV_Position;
#if ALPHA_TEST
	float2 UV       : TEXCOORD0;
#endif
};

VSOutput VSMain(uint vertexId : SV_VertexID)
{
	StructuredBuffer<Vertex>        vertices = ResourceDescriptorHeap[g_root.VertexBufferIndex];
	StructuredBuffer<PerObjectData> objects  = ResourceDescriptorHeap[g_root.ObjectBufferIndex];

	Vertex v        = vertices[vertexId + g_root.VertexOffset];
	float4 worldPos = mul(float4(v.Position, 1.0f), objects[g_root.ObjectIndex].World);

	VSOutput output;
	output.Position = mul(worldPos, g_view.ViewProjection);
#if ALPHA_TEST
	output.UV       = v.UV;
#endif

	return output;
}

#endif // _SHADOW_VS_HLSL_
