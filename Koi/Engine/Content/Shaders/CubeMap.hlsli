#ifndef _KOI_CUBEMAP_HLSLI_
#define _KOI_CUBEMAP_HLSLI_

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

#endif
