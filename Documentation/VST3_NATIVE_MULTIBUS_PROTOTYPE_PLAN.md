# Native VST3 Multi-Event-Bus Prototype — Engineering Plan

## Scope and release boundary

This is a research prototype plan, not a release capability claim. The existing JUCE 8.0.4 VST3 product remains the supported shipping build while the prototype is evaluated. The prototype must not be added to the user-facing VST3 + Standalone package as a second product.

The first milestone proves the Steinberg VST3 SDK's native multi-event-bus behavior independently of JUCE. The later milestone adapts the FI engine and existing editor/audio processor to that wrapper. Neither milestone is complete until automated and host validation pass.

## Verified current architecture

- MadBoyPrakashAudioProcessor is a JUCE AudioProcessor built with JUCE 8.0.4.
- processBlock receives one juce::MidiBuffer and FIRealtimeEngine::generateMidi appends every generated FI event to it.
- The VST3 wrapper exposes one event input and one event output; MIDI channel-count compile definitions affect channels on that bus, not the number of buses.
- FIRealtimeEngine supports 20 composition tracks and 40 percussion pads.
- FIMidiVoiceOwnership already tags event owners as 20 snapshot-track owners, 20 step-generator owners and 40 percussion-pad owners. However, its current ledger is global by MIDI channel + pitch across all owners, and flushOwnedVoiceEvents writes all events into one MidiBuffer.
- Track volume/pan CC7/CC10 events are also currently appended to the shared output buffer.
- The existing Standalone application and JUCE editor are part of the required product and must remain available.

## Prototype milestone 1 — native SDK bus proof

Build a test-only VST3 component using the official Steinberg SDK, with no production FI integration and no release UI. The test component should declare:

- FI SLOT 01 through FI SLOT 20: 20 event output buses, each with 16 MIDI channels.
- FI PERCUSSION: one event output bus, 16 MIDI channels, for the 40 pad generators that do not consume composition slots.

The 21st bus is intentional: percussion pads are separate from the 20 composition slots in the existing FI data model. Do not silently merge percussion into a composition slot or advertise it as an independent output if it is not.

The processor should emit deterministic test Note-On and Note-Off events on selected buses. Each VST3 Event must carry the intended busIndex, sample offset and channel/pitch/velocity data. The SDK's ProcessData::outputEvents is an event-list interface; the event's busIndex identifies its destination bus. Do not assume one IEventList pointer per bus.

Acceptance checks:

1. Component reports exactly 21 event output buses and correct names/channel counts.
2. Host can activate and deactivate each output bus without corrupting the component.
3. Test events carry the expected bus index, channel, note, velocity and sample offset.
4. Note-Offs are delivered to the same bus as their matching Note-Ons.
5. State save/restore and deactivate/reactivate cycles are stable.
6. Steinberg SDK validator (or an equivalent SDK test host) completes without errors.
7. The prototype can be loaded in FL Studio 20.7.2+ and a second VST3 host; bus visibility, activation and actual MIDI routing must be manually checked. SDK validator success alone does not prove FL Studio compatibility.

## Prototype milestone 2 — FI event identity and per-destination MIDI

The FI engine cannot be connected by routing the current merged MIDI buffer by channel. Each composition slot can select MIDI channels 1–16, so 20 slots do not have 20 unique channel IDs. The native wrapper must receive slot identity before the events are merged.

Implement an explicit per-destination generation API, preserving the existing generateMidi(MidiBuffer&) behavior for the JUCE release path until the native wrapper is validated.

Routing map:

- Snapshot owner 0–19 → composition bus 0–19.
- Step-generator owner 20–39 → composition bus 0–19 (local owner identity remains distinct from snapshot owner).
- Percussion-pad owner 40–79 → FI PERCUSSION bus 20.

The current global voice ledger suppresses a Note-On when another owner is already sounding the same MIDI channel/pitch. That is correct for a single merged stream but wrong across independent buses: two separate instruments must be able to play the same note independently. The native path therefore needs voice ownership scoped by destination bus. Within a composition bus, snapshot and step owners may share a ledger; different composition buses must never suppress one another. All 40 pads may share the percussion-bus ledger. Overflow recovery must send All Notes Off to every affected destination, not only the merged output.

Track CC7/CC10, note-on/off, generated percussion events, pending snapshot note-offs, transport stop/seek, section changes and voice-overflow recovery all need explicit destination routing. The current incoming host MIDI must remain available to the JUCE audio instrument path and must not be broadcast to every FI output.

## Native wrapper integration gate

The eventual production wrapper must adapt, not replace or fork, the composition engine. It needs a tested bridge for:

- VST3 process lifecycle, setup, active bus state and real-time thread safety.
- Existing JUCE AudioProcessor audio rendering and MIDI input behavior.
- Per-slot FI MIDI event delivery and the separate percussion bus.
- Existing plugin state serialization, parameter automation and host transport.
- Existing JUCE editor/AudioProcessorEditor embedding and resize/focus behavior.
- Existing Standalone EXE target and the single-product installer/package.
- Failure-safe lifecycle when hosts instantiate, deactivate, restore state, scan or close the plug-in.

A no-editor prototype is not an acceptable final product. The JUCE editor and Standalone application must remain integrated.

## SDK and licensing gate

JUCE 8.0.4's embedded modules/juce_audio_processors/format_types/VST3_SDK/LICENSE.txt states that the embedded SDK is available under the proprietary Steinberg VST3 license or GPLv3; the proprietary route requires a signed agreement before publishing. The JUCE-bundled README also describes the 3.7.x SDK.

The native probe is pinned to Steinberg VST3 SDK 3.8.1 root commit 3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96. Required submodule gitlinks are pinned by that root commit:

- base: fcf9da0bd27a16f7f03773a3a39822f28f5c8477
- cmake: 054c9143cbb8d47fc4694e473f2ee3b4d951a8f5
- pluginterfaces: 4f547e8e102b47de4a8b8aaf343c73b700786372
- public.sdk: 586dc5e6c8012c3e4b01c79389375cbe96bdb1da

The root SDK and each of those four required submodules were checked at the pinned revisions; each exposes the MIT license. The unused doc, tutorials and VSTGUI submodules are not fetched for this no-editor prototype. The SDK root requires CMake 3.25 or newer. The probe preserves the MIT notice in Documentation/STEINBERG_VST3_SDK_3_8_1_MIT_LICENSE.txt.

Do not ship SDK source or binaries under an unverified license path. The existing JUCE 8.0.4-based release's embedded VST3 SDK remains a separate licensing question: its LICENSE.txt offers the proprietary Steinberg VST3 license or GPLv3, and the proprietary route requires a signed agreement before publishing. That existing release licensing status must be resolved before public/commercial distribution.

## Implementation order

1. Pin and license-audit the native SDK dependency.
2. Add the isolated 21-bus test component and automated bus metadata/event tests.
3. Add SDK validation to Windows CI without changing the release package.
4. Complete FL Studio and second-host compatibility checks.
5. Add FI per-destination MIDI generation and regression tests.
6. Build the JUCE processor/audio/editor adapter and verify state/transport/real-time behavior.
7. Replace the shipping VST3 wrapper only after the adapter passes all host gates; retain the existing Standalone EXE.
8. Run the consolidated final Windows package and one final user PC/FL Studio test.

## Evidence references

- Steinberg AudioEffect addEventOutput / getEventOutput: https://steinbergmedia.github.io/vst3_doc/vstsdk/classSteinberg_1_1Vst_1_1AudioEffect.html
- Steinberg multiple dynamic I/O and event-bus examples: https://steinbergmedia.github.io/vst3_dev_portal/pages/Technical+Documentation/Change+History/3.0.0/Multiple+Dynamic+IO.html
- Steinberg ProcessData and outputEvents: https://steinbergmedia.github.io/vst3_doc/vstinterfaces/structSteinberg_1_1Vst_1_1ProcessData.html
- Steinberg event structure and busIndex: https://github.com/steinbergmedia/vst3_pluginterfaces/blob/master/vst/ivstevents.h
- JUCE 8.0.4 VST3 wrapper: https://github.com/juce-framework/JUCE/blob/8.0.4/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp
- JUCE 8.0.4 embedded SDK license: https://github.com/juce-framework/JUCE/blob/8.0.4/modules/juce_audio_processors/format_types/VST3_SDK/LICENSE.txt
- Steinberg current SDK repository and license: https://github.com/steinbergmedia/vst3sdk