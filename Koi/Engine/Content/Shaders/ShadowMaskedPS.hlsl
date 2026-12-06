#include "MeshShaderCommon.hlsl"

void PSMain(float4 pos : SV_Position, float2 uv : TEXCOORD0)
{
	StructuredBuffer<GPUMaterialData> materials = ResourceDescriptorHeap[g_view.MaterialBufferIndex];
	GPUMaterialData mat = materials[g_root.MaterialIndex];

	Texture2D baseColorTex = ResourceDescriptorHeap[mat.BaseColorIndex];

	clip(baseColorTex.Sample(g_linearWrap, uv).a * mat.BaseColorFactor.a - mat.AlphaCutoff);
}
