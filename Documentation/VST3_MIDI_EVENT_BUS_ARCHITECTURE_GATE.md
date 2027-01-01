# VST3 MIDI Event Bus Architecture Gate

## Current production architecture

The shipping JUCE 8.0.4 VST3 wrapper is patched at configure time by
cmake/ApplyJuceVST3MultiBusPatch.cmake. The patch detects the production
processor's mbp::vst3::MultiBusMidiOutput interface and exposes:

- Event Output buses 0–19: FI composition tracks 01–20.
- Event Output bus 20: FI percussion.
- One Event Input bus for host MIDI input.
- Sixteen MIDI channels on each Event Output bus.

The FI realtime engine generates 20 composition buffers and one percussion
buffer independently. The JUCE wrapper converts each enabled destination buffer
to VST3 events, assigns the corresponding Event.busIndex, merges events in
sample-offset order, and submits them to the host. A bounded 2,048-event
staging array prevents unbounded realtime storage. Standalone continues to
receive the merged JUCE MIDI stream; its target is not patched.

## Verification completed in Windows CI

The Windows workflow configures with
MBP_ENABLE_PRODUCTION_VST3_MULTIBUS=ON and
MBP_BUILD_VST3_MULTIBUS_PROBE=ON. It has passed:

- Production JUCE wrapper patch and processor-wiring validation.
- A separately built native Steinberg VST3 SDK probe declaring 20 composition
  Event Outputs plus one percussion Event Output.
- Steinberg SDK validator execution against the probe bundle.
- Production VST3 build and host/editor startup validation.
- Core tests, Standalone startup, and VST3/Standalone packaging.

The test-only SDK probe is not the shipping plug-in. It proves that the pinned
SDK can declare and validate the intended bus topology; it does not prove that
FL Studio routes every production bus to the intended instrument.

## Remaining host acceptance gates

The following still require real host verification in FL Studio 20.7.2+ and a
second VST3 host:

1. Confirm all 21 production Event Output buses are enumerated and can be
   individually activated/deactivated.
2. Route each FI track bus to its intended instrument and verify no cross-talk.
3. Verify note-on/off, sustain, pitch bend, controllers, transport stop/seek,
   state save/restore, and deactivate/reactivate behavior.
4. Confirm the 21-bus output topology survives FL Studio project save/reopen.
5. Confirm the existing Standalone EXE remains unaffected by the VST3-only
   wrapper patch.

## Important Patcher distinction

FL Studio Patcher's From FL Studio > Outputs > Events > Port N connectors
receive events sent by FL Studio MIDI Out channels into a Patcher instance.
They are not automatically the same thing as the VST3 Event Output buses
provided by this plug-in. Do not claim that activating Patcher input ports
creates, enumerates, or routes the plug-in's 21 VST3 output buses. The Patcher
graph still needs its own host-side compatibility test and native preset proof.

## Implementation safeguards

- Do not replace the 21 Event Output buses with 16 MIDI channels or 256 FL
  Studio MIDI port numbers; these are different routing concepts.
- Do not advertise native Patcher graph/cable creation as complete.
- Keep the test-only SDK probe out of the shipping package.
- Preserve the 20 distinct FI track buffers and dedicated percussion buffer.
- Keep invalid bus indices from aliasing valid output buffers.

## Pinned references

- JUCE 8.0.4 VST3 wrapper:
  https://github.com/juce-framework/JUCE/blob/8.0.4/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp
- Steinberg VST3 SDK:
  https://github.com/steinbergmedia/vst3sdk
- Image-Line Patcher manual:
  https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/plugins/Patcher.htm
