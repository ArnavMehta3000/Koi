#include "Interop/Sky.hlsli"

ConstantBuffer<SkyRootConstants> g_root : register(b0);

float4 PSMain(float4 pos : SV_Position, float2 ndc : TEXCOORD0) : SV_Target
{
	// Get world view direction for this pixel
	float4 farPoint = mul(float4(ndc, 1.0, 1.0), g_root.InvViewProjection);
	float3 dir      = normalize(farPoint.xyz / farPoint.w - g_root.CameraPosition);

	TextureCube<float4> cube = ResourceDescriptorHeap[g_root.CubeIndex];
	SamplerState samp        = SamplerDescriptorHeap[g_root.SamplerIndex];

	float3 radiance = cube.SampleLevel(samp, dir, 0).rgb * g_root.Radiance;
	return float4(radiance, 1.0);
}
