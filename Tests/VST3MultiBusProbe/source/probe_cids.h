#pragma once

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Steinberg
{
static const FUID kMBPMultiBusProbeProcessorUID(
    0x7A5D1E31, 0xC2B448E8, 0xA9D30B61, 0xF28C7011);
static const FUID kMBPMultiBusProbeControllerUID(
    0x8C6E2F42, 0xD3C559F9, 0xBAE41C72, 0x039D8122);
}

#define MBPMultiBusProbeCategory "Instrument|Synth"
