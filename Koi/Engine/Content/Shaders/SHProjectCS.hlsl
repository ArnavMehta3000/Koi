#include "Interop/Environment.hlsli"

#include "CubeMap.hlsli"
#include "SH9.hlsli"
#include "External/ml.hlsli"

ConstantBuffer<SHProjectRootConstants> g_root : register(b0);

static const uint kThreads = SH_PROJECT_GROUP_SIZE * SH_PROJECT_GROUP_SIZE;

groupshared float3 gs_sh[kThreads][SH9_COEFFICIENT_COUNT];
groupshared float  gs_weight[kThreads];

// A face texel at uv covers texelSize^2 of the z = 1 plane, seen at distance sqrt(1 + |uv|^2) and
// tilted by the same factor, hence the power of 3/2
void AccumulateSample(float3 dir, float2 uv, float texelSize, float3 radiance, inout float3 sh[SH9_COEFFICIENT_COUNT], inout float weightSum)
{
	float solidAngle = texelSize * texelSize / pow(1.0 + dot(uv, uv), 1.5);

	float basis[SH9_COEFFICIENT_COUNT];
	SH9Basis(dir, basis);

	[unroll]
	for (uint k = 0; k < SH9_COEFFICIENT_COUNT; ++k)
	{
		sh[k] += radiance * basis[k] * solidAngle;
	}
	weightSum += solidAngle;
}

// The texel solid angles only approximate the sphere, so normalise them to 4 pi, then store irradiance
void FinalizeSH(inout float3 sh[SH9_COEFFICIENT_COUNT], float weightSum)
{
	float normalisation = Math::Pi(4.0) / max(weightSum, 1e-6);

	[unroll]
	for (uint k = 0; k < SH9_COEFFICIENT_COUNT; ++k)
	{
		sh[k] *= normalisation * kSH9CosineLobe[k];
	}
}

[numthreads(SH_PROJECT_GROUP_SIZE, SH_PROJECT_GROUP_SIZE, 1)]
void CSMain(uint thread : SV_GroupIndex)
{
	TextureCube<float4> cube = ResourceDescriptorHeap[g_root.CubeIndex];
	SamplerState        samp = SamplerDescriptorHeap[g_root.SamplerIndex];

	float3 sh[SH9_COEFFICIENT_COUNT];
	[unroll]
	for (uint k = 0; k < SH9_COEFFICIENT_COUNT; ++k)
	{
		sh[k] = 0.0;
	}
	float weightSum = 0.0;

	// Each thread takes every kThreads-th sample of the 6 faces
	const uint  size      = g_root.SampleSize;
	const uint  perFace   = size * size;
	const float texelSize = 2.0 / size;
	for (uint i = thread; i < 6 * perFace; i += kThreads)
	{
		const uint face  = i / perFace;
		const uint texel = i % perFace;

		float2 uv  = (float2(texel % size, texel / size) + 0.5) * texelSize - 1.0;
		float3 dir = normalize(CubeFaceDirection(face, uv));

		AccumulateSample(dir, uv, texelSize, cube.SampleLevel(samp, dir, 0).rgb, sh, weightSum);
	}

	[unroll]
	for (uint k = 0; k < SH9_COEFFICIENT_COUNT; ++k)
	{
		gs_sh[thread][k] = sh[k];
	}
	gs_weight[thread] = weightSum;
	GroupMemoryBarrierWithGroupSync();

	// Tree reduction: halve the active threads each step until thread 0 holds the total
	for (uint stride = kThreads / 2; stride > 0; stride >>= 1)
	{
		if (thread < stride)
		{
			[unroll]
			for (uint k = 0; k < SH9_COEFFICIENT_COUNT; ++k)
			{
				gs_sh[thread][k] += gs_sh[thread + stride][k];
			}
			gs_weight[thread] += gs_weight[thread + stride];
		}
		GroupMemoryBarrierWithGroupSync();
	}

	if (thread != 0) return;

	[unroll]
	for (uint k = 0; k < SH9_COEFFICIENT_COUNT; ++k)
	{
		sh[k] = gs_sh[0][k];
	}
	FinalizeSH(sh, gs_weight[0]);

	RWStructuredBuffer<float4> output = ResourceDescriptorHeap[g_root.OutputIndex];
	[unroll]
	for (uint k = 0; k < SH9_COEFFICIENT_COUNT; ++k)
	{
		output[k] = float4(sh[k], 0.0);
	}
}
