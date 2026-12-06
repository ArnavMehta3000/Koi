#include "Common.hlsli"
#include "Interop/Environment.hlsli"

ConstantBuffer<DownsampleCubeRootConstants> g_root : register(b0);

// 2x2 box filter, one face per z
[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
	if (any(id.xy >= g_root.DestSize)) return;

	RWTexture2DArray<float4> source = ResourceDescriptorHeap[g_root.SourceIndex];
	RWTexture2DArray<float4> dest   = ResourceDescriptorHeap[g_root.DestIndex];

	const uint3 base = uint3(id.xy * 2, id.z);
	const float4 sum = source[base] + source[base + uint3(1, 0, 0)] + source[base + uint3(0, 1, 0)] + source[base + uint3(1, 1, 0)];

	dest[id] = sum * 0.25;
}
