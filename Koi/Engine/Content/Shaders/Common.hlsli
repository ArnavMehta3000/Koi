#ifndef _KOI_COMMON_HLSLI_
#define _KOI_COMMON_HLSLI_

#include "Interop/View.hlsli"

ConstantBuffer<ViewConstants> g_view : register(b1);  // B1: Per-view info

SamplerState           g_pointClamp    : register(s0);
SamplerState           g_linearClamp   : register(s1);
SamplerState           g_linearWrap    : register(s2);
SamplerState           g_anisoWrap     : register(s3);
SamplerState           g_latLong       : register(s4);  // wraps U, clamps V
SamplerComparisonState g_shadowCompare : register(s5);

#endif
