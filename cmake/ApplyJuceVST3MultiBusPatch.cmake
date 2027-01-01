# Apply a narrowly-scoped JUCE 8.0.4 VST3 event-bus extension for MBP.
# Only the VST3 wrapper is modified; the Standalone target is unaffected.
set(_mbp_juce_wrapper "${MBP_JUCE_SOURCE_DIR}/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp")
if(NOT EXISTS "${_mbp_juce_wrapper}")
    message(FATAL_ERROR "MBP multi-bus patch: JUCE VST3 wrapper not found: ${_mbp_juce_wrapper}")
endif()

file(READ "${_mbp_juce_wrapper}" _mbp_wrapper_source)
# GitHub's raw JUCE source uses CRLF; normalize before exact anchor matching.
string(REPLACE "\r\n" "\n" _mbp_wrapper_source "${_mbp_wrapper_source}")
set(_mbp_patch_marker "MBP_PRODUCTION_MULTIBUS_PATCH_V1")
string(FIND "${_mbp_wrapper_source}" "${_mbp_patch_marker}" _mbp_already_patched)
if(NOT _mbp_already_patched EQUAL -1)
    message(STATUS "MBP multi-bus patch already applied")
    return()
endif()

function(mbp_replace_once source_var old_text new_text label)
    set(_source "${${source_var}}")
    string(FIND "${_source}" "${old_text}" _found)
    if(_found EQUAL -1)
        message(FATAL_ERROR "MBP multi-bus patch anchor missing: ${label}; JUCE source differs from pinned 8.0.4")
    endif()
    string(REPLACE "${old_text}" "${new_text}" _source "${_source}")
    set(${source_var} "${_source}" PARENT_SCOPE)
endfunction()

mbp_replace_once(_mbp_wrapper_source
"#include <juce_audio_processors/format_types/juce_VST3Common.h>"
"#include <juce_audio_processors/format_types/juce_VST3Common.h>
#include <algorithm>
#include <array>
#include \"VST3/MultiBusMidiOutput.h\"
// MBP_PRODUCTION_MULTIBUS_PATCH_V1"
"include MBP multi-bus adapter")

mbp_replace_once(_mbp_wrapper_source
"           #if JucePlugin_ProducesMidiOutput
            if (dir == Vst::kOutput)
                return 1;
           #endif"
"           #if JucePlugin_ProducesMidiOutput
            if (dir == Vst::kOutput)
            {
                if (dynamic_cast<mbp::vst3::MultiBusMidiOutput*> (pluginInstance) != nullptr)
                    return mbp::vst3::MultiBusMidiOutput::busCount;
                return 1;
            }
           #endif"
"event output bus count")

mbp_replace_once(_mbp_wrapper_source
"           #if JucePlugin_ProducesMidiOutput
            if (dir == Vst::kOutput && index == 0)
            {
                info.mediaType = Vst::kEvent;
                info.direction = dir;

               #ifdef JucePlugin_VSTNumMidiOutputs
                info.channelCount = JucePlugin_VSTNumMidiOutputs;
               #else
                info.channelCount = 16;
               #endif

                toString128 (info.name, TRANS (\"MIDI Output\"));
                info.busType = Vst::kMain;
                return kResultTrue;
            }
           #endif"
"           #if JucePlugin_ProducesMidiOutput
            if (dir == Vst::kOutput)
            {
                if (auto* multiBus = dynamic_cast<mbp::vst3::MultiBusMidiOutput*> (pluginInstance);
                    multiBus != nullptr && isPositiveAndBelow (index, mbp::vst3::MultiBusMidiOutput::busCount))
                {
                    info.mediaType = Vst::kEvent;
                    info.direction = dir;
                    info.channelCount = 16;
                    const auto busName = index == mbp::vst3::MultiBusMidiOutput::percussionBusIndex
                                             ? String (\"FI Percussion\")
                                             : String (\"FI Track \") + String (index + 1).paddedLeft ('0', 2);
                    toString128 (info.name, busName);
                    info.busType = index == 0 ? Vst::kMain : Vst::kAux;
                    return kResultTrue;
                }

                if (index == 0)
                {
                    info.mediaType = Vst::kEvent;
                    info.direction = dir;
                   #ifdef JucePlugin_VSTNumMidiOutputs
                    info.channelCount = JucePlugin_VSTNumMidiOutputs;
                   #else
                    info.channelCount = 16;
                   #endif
                    toString128 (info.name, TRANS (\"MIDI Output\"));
                    info.busType = Vst::kMain;
                    return kResultTrue;
                }
            }
           #endif"
"event output bus metadata")

mbp_replace_once(_mbp_wrapper_source
"           #if JucePlugin_ProducesMidiOutput
            if (index == 0 && dir == Vst::kOutput)
            {
                isMidiOutputBusEnabled = (state != 0);
                return kResultTrue;
            }
           #endif"
"           #if JucePlugin_ProducesMidiOutput
            if (dir == Vst::kOutput)
            {
                if (auto* multiBus = dynamic_cast<mbp::vst3::MultiBusMidiOutput*> (pluginInstance);
                    multiBus != nullptr && isPositiveAndBelow (index, mbp::vst3::MultiBusMidiOutput::busCount))
                {
                    isMultiBusMidiOutputBusEnabled[static_cast<size_t> (index)].store (state != 0);
                    return kResultTrue;
                }

                if (index == 0)
                {
                    isMidiOutputBusEnabled = (state != 0);
                    return kResultTrue;
                }
            }
           #endif"
"event output bus activation")

mbp_replace_once(_mbp_wrapper_source
"       #if JucePlugin_ProducesMidiOutput
        if (isMidiOutputBusEnabled && data.outputEvents != nullptr)
            MidiEventList::pluginToHostEventList (*data.outputEvents, midiBuffer);
       #endif"
"       #if JucePlugin_ProducesMidiOutput
        if (data.outputEvents != nullptr)
        {
            if (auto* multiBus = dynamic_cast<mbp::vst3::MultiBusMidiOutput*> (pluginInstance))
            {
                Steinberg::int32 totalOutputEvents = 0;
                constexpr Steinberg::int32 maxOutputEvents = 2048;
                Steinberg::int32 maximumBusEventCount = 0;

                // Convert each enabled destination once, then collect in rounds.
                // This prevents a busy low-index bus from consuming the whole
                // bounded host queue before later destinations get any events.
                for (int busIndex = 0; busIndex < mbp::vst3::MultiBusMidiOutput::busCount; ++busIndex)
                {
                    auto& busEvents = mbpMultiBusEventLists[static_cast<size_t> (busIndex)];
                    busEvents.clear();
                    if (! isMultiBusMidiOutputBusEnabled[static_cast<size_t> (busIndex)].load())
                        continue;

                    MidiEventList::pluginToHostEventList (
                        busEvents, multiBus->getVST3MidiOutputBuffer (busIndex));
                    maximumBusEventCount = std::max (
                        maximumBusEventCount, busEvents.getEventCount());
                }

                for (Steinberg::int32 eventIndex = 0;
                     eventIndex < maximumBusEventCount && totalOutputEvents < maxOutputEvents;
                     ++eventIndex)
                {
                    for (int busIndex = 0;
                         busIndex < mbp::vst3::MultiBusMidiOutput::busCount
                             && totalOutputEvents < maxOutputEvents;
                         ++busIndex)
                    {
                        if (! isMultiBusMidiOutputBusEnabled[static_cast<size_t> (busIndex)].load())
                            continue;

                        auto& busEvents = mbpMultiBusEventLists[static_cast<size_t> (busIndex)];
                        Steinberg::Vst::Event event;
                        if (busEvents.getEvent (eventIndex, event) == kResultTrue)
                        {
                            event.busIndex = busIndex;
                            auto& queued = mbpMultiBusOutputEvents[static_cast<size_t> (totalOutputEvents)];
                            queued.event = event;
                            queued.sequence = totalOutputEvents;
                            ++totalOutputEvents;
                        }
                    }
                }

                // Merge all destinations into one chronological host event list.
                // Sequence preserves the original order for events at equal offsets.
                std::sort(mbpMultiBusOutputEvents.begin(),
                          mbpMultiBusOutputEvents.begin() + totalOutputEvents,
                          [] (const MBPMultiBusQueuedEvent& a, const MBPMultiBusQueuedEvent& b)
                          {
                              if (a.event.sampleOffset != b.event.sampleOffset)
                                  return a.event.sampleOffset < b.event.sampleOffset;
                              return a.sequence < b.sequence;
                          });

                for (Steinberg::int32 i = 0; i < totalOutputEvents; ++i)
                    data.outputEvents->addEvent (mbpMultiBusOutputEvents[static_cast<size_t> (i)].event);
            }
            else if (isMidiOutputBusEnabled)
            {
                MidiEventList::pluginToHostEventList (*data.outputEvents, midiBuffer);
            }
        }
       #endif"
"multi-bus event emission")

mbp_replace_once(_mbp_wrapper_source
"        inParameterChangedCallback = false;"
"        inParameterChangedCallback = false;
       #if JucePlugin_ProducesMidiOutput
        for (auto& enabled : isMultiBusMidiOutputBusEnabled)
            enabled.store (true);
       #endif"
"initialize multi-bus activation state")

mbp_replace_once(_mbp_wrapper_source
"   #if JucePlugin_ProducesMidiOutput
    std::atomic<bool> isMidiOutputBusEnabled { true };
   #endif"
"   #if JucePlugin_ProducesMidiOutput
    std::atomic<bool> isMidiOutputBusEnabled { true };
    struct MBPMultiBusQueuedEvent
    {
        Steinberg::Vst::Event event {};
        Steinberg::int32 sequence = 0;
    };
    std::array<std::atomic<bool>, mbp::vst3::MultiBusMidiOutput::busCount> isMultiBusMidiOutputBusEnabled {};
    std::array<MBPMultiBusQueuedEvent, 2048> mbpMultiBusOutputEvents {};
    std::array<MidiEventList, mbp::vst3::MultiBusMidiOutput::busCount> mbpMultiBusEventLists {};
   #endif"
"multi-bus wrapper state")

file(WRITE "${_mbp_juce_wrapper}" "${_mbp_wrapper_source}")
message(STATUS "Applied MBP production VST3 multi-bus adapter to JUCE 8.0.4")
