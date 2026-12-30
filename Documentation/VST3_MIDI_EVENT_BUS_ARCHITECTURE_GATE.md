# VST3 MIDI Event Bus Architecture Gate

## Verified baseline

- Product branch at audit: `build/verify-windows-final-20261218`
- Product commit: `f007bbc8e2cfe2ee7b58d8f3b97cb18f515ed2a9`
- JUCE dependency: tag `8.0.4`, fetched by CMake FetchContent.
- Plugin configuration: MIDI input and output enabled; standard JUCE VST3 wrapper.
- Processor interface: one `processBlock(AudioBuffer<float>&, MidiBuffer&)` callback.
- FI realtime generation appends events to that one `MidiBuffer`.

## Upstream source evidence

Pinned source:
`https://github.com/juce-framework/JUCE/blob/8.0.4/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp`

Observed implementation:

- `getBusCount(kEvent, kInput)` returns 1 when MIDI input is enabled.
- `getBusCount(kEvent, kOutput)` returns 1 when MIDI output is enabled.
- `getBusInfo(kEvent, ..., index)` only describes event bus index 0.
- `JucePlugin_VSTNumMidiInputs` and `JucePlugin_VSTNumMidiOutputs` configure the channel count on that one bus (default 16); they do not increase the bus count.

Relevant source ranges in JUCE 8.0.4:
- `getBusCount`: lines 3059–3078.
- Event bus metadata: lines 3132–3175.

## What the current product actually provides

1. One VST3 MIDI Event Input.
2. One VST3 MIDI Event Output.
3. Up to 16 MIDI channels within the event stream.
4. FI maintains up to 20 composition slots internally, but those slots are not exported as 20 separate VST3 event buses.
5. The Patcher VFX Script can split incoming events into 20 pitch zones. That routing is determined by MIDI note number, not by FI slot identity; it is not a substitute for independent per-slot streams.
6. FL Studio's 256 MIDI port numbers are not 256 VST3 Event Buses.

## Implementation options

### A. Native Steinberg VST3 SDK wrapper/adapter

A separate native wrapper could declare multiple event output buses and translate each bus's events to the existing FI engine. This requires a proper adapter around processor lifecycle, state, parameters, threading, event queues, and editor integration. A small SDK prototype must be proven before this becomes the product architecture.

Acceptance gates:
- Enumerate 20 event outputs and activate/deactivate each bus.
- Deliver events to the intended bus without cross-talk or duplicate notes.
- Preserve note-off, sustain, pitch bend, controller and transport behavior.
- Save/restore plugin state and survive host deactivate/reactivate cycles.
- Verify in FL Studio 20.7.2+ and a second VST3 host.
- Preserve Standalone EXE packaging and the existing single-product install.

### B. Explicit separate-instance/channel workflow

Retain JUCE's standard wrapper and document that independent destinations require multiple plugin instances or host-side channel-aware routing. This does not provide 20 buses from one instance.

### C. Patcher pitch-zone router

Keep the current 20-zone VFX script only as an optional pitch splitter. Clearly label its behavior and do not call it 20 independent FI track routing.

## Decision

Do not add fake bus-count compile definitions or claim that MIDI channels/FL Studio MIDI ports are equivalent to VST3 event buses. Prototype option A separately and only integrate it after the host acceptance gates pass. Until then, the release wording is:

> One VST3 MIDI Event Output with 16 MIDI channels; optional Patcher pitch-zone splitting is a separate host-side routing aid.

## References

- JUCE 8.0.4 VST3 wrapper source: https://github.com/juce-framework/JUCE/blob/8.0.4/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp
- Steinberg VST3 SDK: https://github.com/steinbergmedia/vst3sdk
- Image-Line Patcher manual: https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/plugins/Patcher.htm
- Image-Line MIDI scripting manual: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/midi_scripting.htm
