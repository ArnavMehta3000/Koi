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
	Vertex v        = g_vertices[vertexId + g_root.VertexOffset];
	float4 worldPos = mul(float4(v.Position, 1.0f), g_objects[g_root.ObjectIndex].World);

	VSOutput output;
	output.Position = mul(worldPos, g_view.ViewProjection);
#if ALPHA_TEST
	output.UV       = v.UV;
#endif

	return output;
}

#endif // _SHADOW_VS_HLSL_
