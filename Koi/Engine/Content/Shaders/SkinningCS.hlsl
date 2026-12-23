#include "Interop/Mesh.hlsli"

ConstantBuffer<SkinningRootConstants> g_root : register(b0);

RWStructuredBuffer<Vertex>     g_vertices : register(u0);  // the bind pose
RWStructuredBuffer<SkinVertex> g_skin     : register(u1);
RWStructuredBuffer<BoneMatrix> g_bones    : register(u2);  // every skinned object's, back to back
RWStructuredBuffer<Vertex>     g_output   : register(u3);

[numthreads(64, 1, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
	if (id.x >= g_root.VertexCount) return;

	Vertex     v = g_vertices[id.x];
	SkinVertex s = g_skin[id.x];

	const uint4 joints = uint4(s.Joints01 & 0xFFFF, s.Joints01 >> 16, s.Joints23 & 0xFFFF, s.Joints23 >> 16) + g_root.BoneOffset;

	// Blending the matrices first is linear blend skinning: one transform per vertex
	const float4x4 m = g_bones[joints.x].Transform * s.Weights.x
	                 + g_bones[joints.y].Transform * s.Weights.y
	                 + g_bones[joints.z].Transform * s.Weights.z
	                 + g_bones[joints.w].Transform * s.Weights.w;

	v.Position    = mul(float4(v.Position, 1.0f), m).xyz;
	v.Normal      = normalize(mul(v.Normal, (float3x3)m));
	v.Tangent.xyz = normalize(mul(v.Tangent.xyz, (float3x3)m));

	g_output[id.x] = v;
}
