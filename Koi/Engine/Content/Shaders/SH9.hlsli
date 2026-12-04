#ifndef _KOI_SH9_HLSLI_
#define _KOI_SH9_HLSLI_
#include "Interop/Environment.hlsli"

// Real L2 spherical harmonics at unit direction n, bands 0..2 in (l, m) order
void SH9Basis(float3 n, out float basis[SH9_COEFFICIENT_COUNT])
{
	basis[0] = 0.282095;
	basis[1] = 0.488603 * n.y;
	basis[2] = 0.488603 * n.z;
	basis[3] = 0.488603 * n.x;
	basis[4] = 1.092548 * n.x * n.y;
	basis[5] = 1.092548 * n.y * n.z;
	basis[6] = 0.315392 * (3.0 * n.z * n.z - 1.0);
	basis[7] = 1.092548 * n.x * n.z;
	basis[8] = 0.546274 * (n.x * n.x - n.y * n.y);
}

// Clamped-cosine convolution per band [Ramamoorthi and Hanrahan 2001]: radiance SH -> irradiance SH
static const float kSH9CosineLobe[SH9_COEFFICIENT_COUNT] =
{
	3.141593,
	2.094395, 2.094395, 2.094395,
	0.785398, 0.785398, 0.785398, 0.785398, 0.785398,
};

#endif
