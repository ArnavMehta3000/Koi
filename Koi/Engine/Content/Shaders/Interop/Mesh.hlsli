#ifndef _KOI_INTEROP_MESH_HLSLI_
#define _KOI_INTEROP_MESH_HLSLI_
#include "Interop.hlsli"

KOI_INTEROP_BEGIN

// StructuredBuffer element of every mesh's one interleaved vertex stream
struct Vertex
{
	Vector3 Position;
	Vector3 Normal;
	Vector4 Tangent;
	Vector2 UV;
};
KOI_CHECK_SIZE(Vertex, 48);

// Parallel to Vertex in a skinned mesh. Joints are four u16 indices into the mesh's bone list, two per u32
struct SkinVertex
{
	Vector4 Weights;
	u32     Joints01;
	u32     Joints23;
};
KOI_CHECK_SIZE(SkinVertex, 24);

// StructuredBuffer element, one per drawn entity. Rebuilt every frame
struct PerObjectData
{
	Matrix World;
	Matrix NormalMatrix;  // transpose(inverse(World)); shader uses the upper 3x3
};
KOI_CHECK_SIZE(PerObjectData, 128);

// StructuredBuffer element, one per material
struct GPUMaterialData
{
	Vector4         BaseColorFactor;
	Vector3         EmissiveFactor;
	f32             MetallicFactor;
	f32             RoughnessFactor;
	f32             NormalScale;
	f32             OcclusionStrength;
	f32             AlphaCutoff;
	DescriptorIndex BaseColorIndex;
	DescriptorIndex MetallicRoughnessIndex;
	DescriptorIndex NormalIndex;
	DescriptorIndex OcclusionIndex;
	DescriptorIndex EmissiveIndex;
};
KOI_CHECK_SIZE(GPUMaterialData, 68);

// Root constants for every mesh draw (GBuffer, Shadow)
struct DrawRootConstants
{
	DescriptorIndex ObjectBufferIndex;    // StructuredBuffer<PerObjectData>
	u32             ObjectIndex;          // element inside that buffer
	u32             MaterialIndex;        // slot in the material table
	DescriptorIndex VertexBufferIndex;    // StructuredBuffer<Vertex>
	u32             VertexOffset;         // added to SV_VertexID to index the shared vertex buffer
};
KOI_CHECK_SIZE(DrawRootConstants, 20);

// StructuredBuffer element: a bone's inverse bind times its joint's pose, in model space
struct BoneMatrix
{
	Matrix Transform;
};
KOI_CHECK_SIZE(BoneMatrix, 64);

// Root constants for SkinningCS, one dispatch per skinned object
struct SkinningRootConstants
{
	DescriptorIndex VertexBufferIndex;  // StructuredBuffer<Vertex>, the bind pose
	DescriptorIndex SkinBufferIndex;    // StructuredBuffer<SkinVertex>
	DescriptorIndex BoneBufferIndex;    // StructuredBuffer<BoneMatrix>, every skinned object's bones back to back
	u32             BoneOffset;         // where this object's bones start
	DescriptorIndex OutputIndex;        // RWStructuredBuffer<Vertex>
	u32             VertexCount;
};
KOI_CHECK_SIZE(SkinningRootConstants, 24);

KOI_INTEROP_END

#endif
