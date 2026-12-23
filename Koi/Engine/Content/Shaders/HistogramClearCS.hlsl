#include "Interop/PostProcess.hlsli"

RWStructuredBuffer<uint> g_histogram : register(u0);

[numthreads(HISTOGRAM_BIN_COUNT, 1, 1)]
void CSMain(uint groupIndex : SV_GroupIndex)
{
	g_histogram[groupIndex] = 0;
}
