#ifndef _KOI_INTEROP_POST_PROCESS_HLSLI_
#define _KOI_INTEROP_POST_PROCESS_HLSLI_
#include "Interop.hlsli"

KOI_INTEROP_BEGIN

enum class Tonemapper : u32
{
	ACES,
	AgX,
	PBRNeutral,
	Hable,
	Reinhard,
	None,  // clamped, for checking exposure on its own
};

struct TonemapRootConstants
{
	DescriptorIndex HDRTextureIndex;  // SRV
	DescriptorIndex LDRTextureIndex;  // UAV
	DescriptorIndex ExposureIndex;    // SRV, one float; INVALID_DESCRIPTOR = exposure 1
	Tonemapper      Operator;
};
KOI_CHECK_SIZE(TonemapRootConstants, 16);

// Bin 0 holds pixels darker than MinLogLuminance and stays out of the average
static const u32 HISTOGRAM_BIN_COUNT = 256;

struct HistogramRootConstants
{
	DescriptorIndex HDRTextureIndex;  // SRV
	DescriptorIndex HistogramIndex;   // UAV
	f32             MinLogLuminance;
	f32             InvLogLuminanceRange;
};
KOI_CHECK_SIZE(HistogramRootConstants, 16);

struct ExposureRootConstants
{
	DescriptorIndex HistogramIndex;  // SRV
	DescriptorIndex ExposureIndex;   // UAV
	f32             MinLogLuminance;
	f32             LogLuminanceRange;
	f32             PixelCount;
	f32             KeyValue;
	f32             ExposureCompensation;  // EV
};
KOI_CHECK_SIZE(ExposureRootConstants, 28);

struct BlitRootConstants
{
	DescriptorIndex SourceIndex;
};
KOI_CHECK_SIZE(BlitRootConstants, 4);

enum class CaptureMode : u32 { Color, LinearDepth };

// Root constants for the target capture pass
struct CaptureRootConstants
{
	DescriptorIndex SourceIndex;
	DescriptorIndex PreviewIndex;  // UAV
	CaptureMode     Mode;
	u32             ChannelMask;   // bit per RGBA channel
	f32             RangeMin;
	f32             RangeMax;
	f32             Near;
	f32             Far;
};
KOI_CHECK_SIZE(CaptureRootConstants, 32);

KOI_INTEROP_END

#endif
