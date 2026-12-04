#pragma once
#include <tracy/tracy/Tracy.hpp>
#include "Koi/Engine/Diagnostics/FrameStats.h"

#define KOI_SCOPE(name) ZoneScopedN(name); ::koi::FrameStatScope ___koi_frame_stat{ name }

#define KOI_SCOPE_TRANSIENT(name) ZoneTransientN(___tracy_scoped_zone, (name).data(), true); ::koi::FrameStatScope ___koi_frame_stat{ name }
