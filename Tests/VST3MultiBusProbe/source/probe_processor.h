#pragma once

#include "public.sdk/source/vst/vstaudioeffect.h"

namespace Steinberg
{
class MBPMultiBusProbeProcessor final : public Vst::AudioEffect
{
public:
    MBPMultiBusProbeProcessor();

    static FUnknown* createInstance(void*)
    {
        return static_cast<Vst::IAudioProcessor*>(new MBPMultiBusProbeProcessor());
    }

    tresult PLUGIN_API initialize(FUnknown* context) SMTG_OVERRIDE;
    tresult PLUGIN_API terminate() SMTG_OVERRIDE;
    tresult PLUGIN_API setActive(TBool state) SMTG_OVERRIDE;
    tresult PLUGIN_API setupProcessing(Vst::ProcessSetup& setup) SMTG_OVERRIDE;
    tresult PLUGIN_API canProcessSampleSize(int32 symbolicSampleSize) SMTG_OVERRIDE;
    tresult PLUGIN_API process(Vst::ProcessData& data) SMTG_OVERRIDE;
    tresult PLUGIN_API setState(IBStream* state) SMTG_OVERRIDE;
    tresult PLUGIN_API getState(IBStream* state) SMTG_OVERRIDE;

private:
    static constexpr int compositionBusCount = 20;
    static constexpr int percussionBusIndex = compositionBusCount;
    static constexpr int totalEventBusCount = compositionBusCount + 1;
    static constexpr int stateMagic = 0x4D425031;
};
}
