#include "Interop/Environment.hlsli"

#include "External/ml.hlsli"

ConstantBuffer<EquirectToCubeRootConstants> g_root : register(b0);

// Center of the image is -Z, its top row is +Y
float2 DirectionToLatLong(float3 dir, float rotation)
{
	float longitude = atan2(dir.x, -dir.z) - rotation;
	float latitude  = acos(clamp(dir.y, -1.0, 1.0));
	return float2(longitude / Math::Pi(2.0) + 0.5, latitude / Math::Pi(1.0));
}

// D3D cube face order +X -X +Y -Y +Z -Z; uv in [-1, 1] with v pointing down the face
float3 CubeFaceDirection(uint face, float2 uv)
{
	switch (face)
	{
	case 0:  return float3( 1.0,  -uv.y, -uv.x);
	case 1:  return float3(-1.0,  -uv.y,  uv.x);
	case 2:  return float3( uv.x,  1.0,   uv.y);
	case 3:  return float3( uv.x, -1.0,  -uv.y);
	case 4:  return float3( uv.x, -uv.y,  1.0);
	default: return float3(-uv.x, -uv.y, -1.0);
	}
}

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
	if (any(id.xy >= g_root.FaceSize)) return;

	Texture2D<float4>        image = ResourceDescriptorHeap[g_root.ImageIndex];
	SamplerState             samp  = SamplerDescriptorHeap[g_root.SamplerIndex];
	RWTexture2DArray<float4> cube  = ResourceDescriptorHeap[g_root.CubeIndex];

	float2 uv  = (float2(id.xy) + 0.5) / g_root.FaceSize * 2.0 - 1.0;
	float3 dir = normalize(CubeFaceDirection(id.z, uv));

	cube[id] = float4(image.SampleLevel(samp, DirectionToLatLong(dir, g_root.Rotation), 0).rgb, 1.0);
}
