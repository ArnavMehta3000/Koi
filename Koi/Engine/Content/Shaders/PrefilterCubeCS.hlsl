#include "Common.hlsli"
#include "Interop/Environment.hlsli"

#include "CubeMap.hlsli"
#include "External/ml.hlsli"

ConstantBuffer<PrefilterCubeRootConstants> g_root : register(b0);

static const uint kSampleCount = 128;

// GGX-filtered radiance around N, assuming V = R = N
// Filtered importance sampling: each sample reads the mip whose texel matches its solid angle
[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
	if (any(id.xy >= g_root.OutputSize)) return;

	TextureCube<float4>      environment = ResourceDescriptorHeap[g_root.EnvironmentIndex];
	RWTexture2DArray<float4> output      = ResourceDescriptorHeap[g_root.OutputIndex];

	float2 uv = (float2(id.xy) + 0.5) / g_root.OutputSize * 2.0 - 1.0;
	float3 N  = normalize(CubeFaceDirection(id.z, uv));

	// A mirror needs no filtering, and the GGX pdf is a spike there
	if (g_root.Roughness <= 0.0)
	{
		output[id] = float4(environment.SampleLevel(g_linearClamp, N, 0).rgb, 1.0);
		return;
	}

	const float3x3 basis      = Geometry::GetBasis(N);  // rows T, B, N
	const float    texelAngle = Math::Pi(4.0) / (6.0 * g_root.SourceSize * g_root.SourceSize);
	const float    maxLod     = g_root.SourceMips - 1.0;

	float3 sum    = 0.0;
	float  weight = 0.0;
	for (uint i = 0; i < kSampleCount; ++i)
	{
		float3 localH = ImportanceSampling::NDF::GetRay(Sequence::Hammersley2D(i, kSampleCount), g_root.Roughness);
		float3 H      = localH.x * basis[0] + localH.y * basis[1] + localH.z * basis[2];
		float3 L      = reflect(-N, H);

		float NoL = dot(N, L);
		if (NoL <= 0.0) continue;

		// V = N, so VoH = NoH
		float pdf         = ImportanceSampling::NDF::GetPDF(g_root.Roughness, localH.z, localH.z);
		float sampleAngle = 1.0 / (kSampleCount * pdf);
		float lod         = clamp(0.5 * log2(sampleAngle / texelAngle) + 1.0, 0.0, maxLod);  // +1 smooths the remaining noise

		sum    += environment.SampleLevel(g_linearClamp, L, lod).rgb * NoL;
		weight += NoL;
	}

	output[id] = float4(sum / max(weight, 1e-4), 1.0);
}
