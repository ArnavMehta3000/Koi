#include "Common.hlsli"
#include "Interop/Lighting.hlsli"
#include "SH9.hlsli"
#include "External/ml.hlsli"

ConstantBuffer<LightingRootConstants> g_root : register(b0);

static const float kMinRoughness = 0.089;  // Keeps the GGX peak in half-float range
static const float kMaxRadiance  = 32000.0;

// 1 = fully lit, 0 = fully shadowed
float SampleShadow(GPULight light, float3 worldPos, float3 N, float ndotl)
{
	if (light.ShadowMapIndex == INVALID_DESCRIPTOR) return 1.0;

	Texture2D<float> shadowMap = ResourceDescriptorHeap[light.ShadowMapIndex];

	float2 texelSize;
	shadowMap.GetDimensions(texelSize.x, texelSize.y);
	texelSize = 1.0 / texelSize;

	// Normal offset: push the lookup off the surface by about one shadow texel in world units
	float  worldPerTexel = 2.0 / max(length(light.ShadowMatrix._11_21_31), 1e-6) * texelSize.x;
	float  slope         = sqrt(saturate(1.0 - ndotl * ndotl));
	float3 samplePos     = worldPos + N * worldPerTexel * (1.0 + 2.0 * slope);

	float4 lightClip = mul(float4(samplePos, 1.0), light.ShadowMatrix);
	float3 ndc       = lightClip.xyz / lightClip.w;
	if (any(abs(ndc.xy) > 1.0) || ndc.z > 1.0) return 1.0;  // outside the map

	// Clip space -> UV: y flips because NDC is bottom-up and texture space is top-down
	float2 uv        = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
	float  reference = ndc.z - light.ShadowBias;

	// 3x3 PCF. Each tap is already bilinear-filtered across 4 texels by the comparison
	// sampler, so this is a 4x4-ish kernel for 9 taps
	float sum = 0.0;
	[unroll]
	for (int y = -1; y <= 1; ++y)
	{
		[unroll]
		for (int x = -1; x <= 1; ++x)
		{
			sum += shadowMap.SampleCmpLevelZero(g_shadowCompare, uv + float2(x, y) * texelSize, reference);
		}
	}

	return sum / 9.0;
}

// The buffer already holds irradiance (cosine lobe applied); L2 can ring negative around a bright sun
float3 EvaluateIrradianceSH(StructuredBuffer<float4> sh, float3 N)
{
	float basis[SH9_COEFFICIENT_COUNT];
	SH9Basis(N, basis);

	float3 irradiance = 0.0;
	[unroll]
	for (uint k = 0; k < SH9_COEFFICIENT_COUNT; ++k)
	{
		irradiance += sh[k].rgb * basis[k];
	}
	return max(irradiance, 0.0);
}

// Inverse square, windowed to reach zero at range
float PointAttenuation(float distSq, float range)
{
	float ratioSq = distSq / max(range * range, 1e-4);
	float window  = saturate(1.0 - ratioSq * ratioSq);
	return window * window / max(distSq, 1e-4);
}

float4 PSMain(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
	Texture2D<float4> albedoTex   = ResourceDescriptorHeap[g_root.AlbedoIndex];
	Texture2D<float2> normalTex   = ResourceDescriptorHeap[g_root.NormalIndex];
	Texture2D<float4> materialTex = ResourceDescriptorHeap[g_root.MaterialIndex];
	Texture2D<float>  depthTex    = ResourceDescriptorHeap[g_root.DepthIndex];

	// The G-buffer is the same size as this pass's target, so SV_Position already names the exact texel
	// Normals and material IDs must not be blended
	// `uv` is still needed below, where the clip-space reconstruction wants it
	int3 texel = int3(pos.xy, 0);

	float depth = depthTex.Load(texel).r;
	if (depth >= 1.0) return float4(0.0, 0.0, 0.0, 1.0);  // background: no geometry here

	// Reconstruct world position from clip space
	float4 clip     = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, depth, 1.0);
	float4 world    = mul(clip, g_view.InvViewProjection);
	float3 worldPos = world.xyz / world.w;

	float4 albedoSample = albedoTex.Load(texel);
	float3 albedo       = albedoSample.rgb;
	float  ao           = albedoSample.a;

	float3 N = Packing::DecodeUnitVector(normalTex.Load(texel));

	float2 material  = materialTex.Load(texel).rg;
	float roughness  = max(material.r, kMinRoughness);
	float metallic   = material.g;
	float3 V         = normalize(g_view.CameraPosition - worldPos);

	float ndotv = max(dot(N, V), 1e-4);

	float3 diffuseAlbedo, F0;
	BRDF::ConvertBaseColorMetalnessToAlbedoRf0(albedo, metallic, diffuseAlbedo, F0);

	float3 color = 0.0;
	if (g_root.IrradianceSHIndex != INVALID_DESCRIPTOR)
	{
		StructuredBuffer<float4> sh           = ResourceDescriptorHeap[g_root.IrradianceSHIndex];
		TextureCube<float4>      specularCube = ResourceDescriptorHeap[g_root.SpecularCubeIndex];

		// Same Lambert 1/pi as the direct lights
		float3 irradiance = EvaluateIrradianceSH(sh, N) * g_root.SkyRadiance;
		float3 diffuse    = diffuseAlbedo * irradiance / Math::Pi(1.0);

		// Split sum: prefiltered radiance * the BRDF integrated over the hemisphere
		float3 R           = reflect(-V, N);
		float  lod         = material.r * (g_root.SpecularMips - 1.0);
		float3 prefiltered = specularCube.SampleLevel(g_linearClamp, R, lod).rgb * g_root.SkyRadiance;
		float3 envSpecular = BRDF::EnvironmentTerm(F0, ndotv, roughness);

		color += (diffuse * (1.0 - envSpecular) + prefiltered * envSpecular) * ao;
	}

	StructuredBuffer<GPULight> lights = ResourceDescriptorHeap[g_root.LightBufferIndex];
	for (uint i = 0; i < g_root.LightCount; ++i)
	{
		GPULight light = lights[i];

		float3 L     = float3(0.0, 0.0, 0.0);
		float  atten = 1.0;
		if (light.Type == LightType::Directional)  // points along the entity's forward
		{
			L = normalize(-light.Direction);
		}
		else                                       // point: attenuate toward Range
		{
			float3 toLight = light.Position - worldPos;
			float distSq   = dot(toLight, toLight);
			L              = toLight / sqrt(max(distSq, 1e-8));
			atten          = PointAttenuation(distSq, light.Range);
		}

		float ndotl = saturate(dot(N, L));
		float3 H    = normalize(L + V);
		float ndoth = saturate(dot(N, H));
		float vdoth = saturate(dot(V, H));

		float3 F        = BRDF::FresnelTerm_Schlick(F0, vdoth);
		float  D        = BRDF::DistributionTerm_GGX(roughness, ndoth);
		float  G        = BRDF::GeometryTermMod_SmithCorrelated(roughness, ndotl, ndotv, vdoth, ndoth);
		float3 diffuse  = (1.0 - F) * diffuseAlbedo * BRDF::DiffuseTerm_Lambert(roughness, ndotl, ndotv, vdoth);
		float3 specular = F * D * G;

		float3 radiance = light.Color * light.Intensity * atten;
		color += (diffuse + specular) * ndotl * radiance * SampleShadow(light, worldPos, N, ndotl);
	}

	return float4(min(color, kMaxRadiance), 1.0);
}
