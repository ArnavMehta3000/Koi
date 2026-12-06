#include "Interop/Mesh.hlsli"

ConstantBuffer<SkinningRootConstants> g_root : register(b0);

[numthreads(64, 1, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
	if (id.x >= g_root.VertexCount) return;

	StructuredBuffer<Vertex>       vertices = ResourceDescriptorHeap[g_root.VertexBufferIndex];
	StructuredBuffer<SkinVertex>   skin     = ResourceDescriptorHeap[g_root.SkinBufferIndex];
	StructuredBuffer<BoneMatrix>   bones    = ResourceDescriptorHeap[g_root.BoneBufferIndex];
	RWStructuredBuffer<Vertex>     output   = ResourceDescriptorHeap[g_root.OutputIndex];

	Vertex     v = vertices[id.x];
	SkinVertex s = skin[id.x];

	const uint4 joints = uint4(s.Joints01 & 0xFFFF, s.Joints01 >> 16, s.Joints23 & 0xFFFF, s.Joints23 >> 16) + g_root.BoneOffset;

	// Blending the matrices first is linear blend skinning: one transform per vertex
	const float4x4 m = bones[joints.x].Transform * s.Weights.x
	                 + bones[joints.y].Transform * s.Weights.y
	                 + bones[joints.z].Transform * s.Weights.z
	                 + bones[joints.w].Transform * s.Weights.w;

	v.Position    = mul(float4(v.Position, 1.0f), m).xyz;
	v.Normal      = normalize(mul(v.Normal, (float3x3)m));
	v.Tangent.xyz = normalize(mul(v.Tangent.xyz, (float3x3)m));

	output[id.x] = v;
}
