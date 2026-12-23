#ifndef _MESH_SHADER_COMMON_HLSL_
#define _MESH_SHADER_COMMON_HLSL_

#include "Common.hlsli"
#include "Interop/Mesh.hlsli"

ConstantBuffer<DrawRootConstants> g_root : register(b0);

// Read-only, but every buffer is bound as a UAV
RWStructuredBuffer<Vertex>          g_vertices  : register(u0);
RWStructuredBuffer<PerObjectData>   g_objects   : register(u1);
RWStructuredBuffer<GPUMaterialData> g_materials : register(u2);

#endif // _MESH_SHADER_COMMON_HLSL_
