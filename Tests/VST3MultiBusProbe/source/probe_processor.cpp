#include "probe_processor.h"
#include "probe_cids.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/vst/ivstevents.h"

#include <algorithm>
#include <array>
#include <string>

namespace Steinberg
{
MBPMultiBusProbeProcessor::MBPMultiBusProbeProcessor()
{
    setControllerClass(kMBPMultiBusProbeControllerUID);
}

tresult PLUGIN_API MBPMultiBusProbeProcessor::initialize(FUnknown* context)
{
    const auto result = AudioEffect::initialize(context);
    if (result != kResultOk)
        return result;

    addAudioOutput(STR16("Silent Probe Output"), Vst::SpeakerArr::kStereo,
                   Vst::kMain, Vst::BusInfo::kDefaultActive);

    for (int index = 0; index < compositionBusCount; ++index)
    {
        std::u16string name = u"FI SLOT ";
        if (index + 1 < 10)
            name.push_back(u'0');
        name.push_back(static_cast<char16_t>(u'0' + ((index + 1) / 10)));
        name.push_back(static_cast<char16_t>(u'0' + ((index + 1) % 10)));
        addEventOutput(reinterpret_cast<const TChar*>(name.c_str()), 16,
                       index == 0 ? Vst::kMain : Vst::kAux,
                       Vst::BusInfo::kDefaultActive);
    }

    addEventOutput(STR16("FI PERCUSSION"), 16, Vst::kAux,
                   Vst::BusInfo::kDefaultActive);
    return kResultOk;
}

tresult PLUGIN_API MBPMultiBusProbeProcessor::terminate()
{
    return AudioEffect::terminate();
}

tresult PLUGIN_API MBPMultiBusProbeProcessor::setActive(TBool state)
{
    return AudioEffect::setActive(state);
}

tresult PLUGIN_API MBPMultiBusProbeProcessor::setupProcessing(Vst::ProcessSetup& setup)
{
    return AudioEffect::setupProcessing(setup);
}

tresult PLUGIN_API MBPMultiBusProbeProcessor::canProcessSampleSize(int32 symbolicSampleSize)
{
    return symbolicSampleSize == Vst::kSample32 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API MBPMultiBusProbeProcessor::process(Vst::ProcessData& data)
{
    if (data.outputs != nullptr)
    {
        for (int bus = 0; bus < data.numOutputs; ++bus)
        {
            auto& audioBus = data.outputs[bus];
            if (audioBus.channelBuffers32 == nullptr)
                continue;
            for (int channel = 0; channel < audioBus.numChannels; ++channel)
                if (audioBus.channelBuffers32[channel] != nullptr)
                    std::fill_n(audioBus.channelBuffers32[channel], data.numSamples, 0.0f);
        }
    }

    if (data.outputEvents == nullptr || data.numSamples <= 0)
        return kResultOk;

    // Send all note-ons first and all note-offs second so the event list remains
    // ordered by sample position across the complete set of active output buses.
    for (int bus = 0; bus < totalEventBusCount; ++bus)
    {
        const auto* eventBus = getEventOutput(bus);
        if (eventBus == nullptr || !eventBus->isActive())
            continue;

        Vst::Event event {};
        event.busIndex = bus;
        event.sampleOffset = 0;
        event.ppqPosition = 0.0;
        event.flags = 0;
        event.type = Vst::Event::kNoteOnEvent;
        event.noteOn.channel = static_cast<int16>(bus % 16);
        event.noteOn.pitch = static_cast<int16>(48 + bus);
        event.noteOn.tuning = 0.0f;
        event.noteOn.velocity = 0.75f;
        event.noteOn.length = 0;
        event.noteOn.noteId = bus;
        if (data.outputEvents->addEvent(event) != kResultOk)
            return kResultFalse;
    }

    for (int bus = 0; bus < totalEventBusCount; ++bus)
    {
        const auto* eventBus = getEventOutput(bus);
        if (eventBus == nullptr || !eventBus->isActive())
            continue;

        Vst::Event event {};
        event.busIndex = bus;
        event.sampleOffset = std::max(0, data.numSamples - 1);
        event.ppqPosition = 0.0;
        event.flags = 0;
        event.type = Vst::Event::kNoteOffEvent;
        event.noteOff.channel = static_cast<int16>(bus % 16);
        event.noteOff.pitch = static_cast<int16>(48 + bus);
        event.noteOff.velocity = 0.0f;
        event.noteOff.noteId = bus;
        event.noteOff.tuning = 0.0f;
        data.outputEvents->addEvent(event);
    }

    return kResultOk;
}

tresult PLUGIN_API MBPMultiBusProbeProcessor::setState(IBStream* state)
{
    if (state == nullptr)
        return kResultFalse;
    IBStreamer stream(state, kLittleEndian);
    int32 marker = 0;
    if (!stream.readInt32(marker))
        return kResultOk; // Empty state restores the deterministic default probe state.
    return marker == stateMagic ? kResultOk : kResultFalse;
}

tresult PLUGIN_API MBPMultiBusProbeProcessor::getState(IBStream* state)
{
    if (state == nullptr)
        return kResultFalse;
    IBStreamer stream(state, kLittleEndian);
    return stream.writeInt32(stateMagic) ? kResultOk : kResultFalse;
}
}
