# FL Studio Patcher – Multi-Instrument MIDI Routing

## Purpose

MAD BOY PRAKASH – ULTIMATE STUDIO is the MIDI composition/generation source. It does not contain its own synthesizer, sample player, or instrument sound library. Sound is produced by instruments already available in FL Studio (for example FLEX, Sytrus, Harmor, DirectWave) or compatible third-party VST instruments.

FL Studio Patcher is the intended routing layer. Its green Event links carry note/MIDI data; its yellow Audio links carry sound. The official Patcher manual describes activating plugin inputs/outputs and connecting compatible Event and Audio nodes.

## Preferred layout: generator and instruments inside one Patcher

1. In FL Studio 20.7.2, add Patcher to a Channel Rack channel and open its Map.
2. Add the MAD BOY PRAKASH VST3 generator to the Map. Enable its MIDI generator and choose a pattern, root note, scale, tempo, velocity, gate, and MIDI channel.
3. Add the required FL Studio native or third-party instrument plugins to the same Map.
4. Show Event links. If the generator exposes an Event output, drag its green output node to the green Event input of each intended instrument. Patcher permits compatible Event links and can expose extra connectors from a plugin's right-click Inputs / Outputs menu.
5. Connect each instrument's yellow Audio output to the Patcher audio output path. Where the Patcher node exposes multiple audio outputs, activate the needed connectors and route them to the desired outputs/host mixer paths.
6. Play a short test pattern at low monitoring volume. Confirm that each instrument responds and that its audio reaches FL Studio. Save the Patcher preset after verifying the graph.

The exact Event connector availability depends on the plugin wrapper and host integration. The current project has not been tested inside the user's FL Studio installation; treat the connector visibility check in step 4 as a required compatibility test, not a guaranteed result. The supplied 20-zone VFX router partitions the legal MIDI note range 0–127 into contiguous, non-overlapping default pitch zones. It is a pitch-zone splitter, not 20 independent FI track streams; a note is routed by pitch, so instruments do not receive unrestricted full-range notes unless the user edits the zones. If edited zones overlap, the router drops ambiguous notes instead of silently choosing the first slot; reversed ranges are ignored.

## If MAD BOY is loaded in a Mixer FX slot

Image-Line documents a MIDI Out port bridge for sending Event data into a Patcher instance in an FX slot:

1. Add a MIDI Out channel and assign it a free port (the manual uses Port 5 as an example).
2. In the Patcher FX instance, right-click From FL Studio, activate Patcher > Outputs > Events > that same port.
3. Connect the resulting green Event output to the target instrument's Event input.
4. Connect the instrument's yellow Audio output through the Patcher audio path and verify the Mixer routing.

This is the documented FL Studio MIDI Out-to-Patcher input route. It is not evidence that a MIDI stream generated inside an arbitrary VST3 can automatically be sent back through a MIDI Out channel. For that direction, use a visible Patcher Event output from the generator, or a host-supported MIDI output route that has been explicitly verified.

## Priority workflow: user selects instruments, MAD BOY automates routing

- The user manually chooses which FL Studio native or compatible third-party instruments to use.
- MAD BOY PRAKASH should perform as much of the subsequent Patcher setup as the host safely permits.
- The user should not have to manually draw every cable for each song.
- The automation must never silently replace instruments, overwrite a user's existing patch, or change unrelated project routing. Provide preview/confirmation and a clear undo/recovery path.

### Supported companion bridge

The official FL Studio MIDI Scripting API exposes Channel Rack and Mixer operations, including selected-channel inspection, plugin-name lookup, channel renaming, channel-to-Mixer routing and Mixer Track labels. A one-time MAD BOY controller script can use these operations to reduce repetitive setup for selected Channel Rack instruments.

This is not Patcher Map editing. The documented MIDI Scripting API does not expose a Patcher graph object model or functions for inserting arbitrary modules and creating Event/Audio links. See `Documentation/FL_STUDIO_AUTOMATION_BRIDGE.md`.

### Two complementary modes (both remain in scope)

1. **Automatic Patcher Routing – highest priority:** after the user selects instruments, MAD BOY creates or applies the appropriate routing setup with minimal manual connection work. The supported companion bridge may automate Channel Rack/Mixer preparation. Patcher Map graph creation still requires a separately validated host integration or generated/importable preset.
2. **Patcher Setup Assistant – retained fallback:** when full graph automation is unavailable, guide the user step by step, identify missing links, show a routing map/checklist, and help save a reusable Patcher preset. This mode must remain available.

## Channel assignment and what it means

The MIDI Generation workspace offers MIDI channels 1–16. Generated note-on and matching note-off messages carry the selected channel; an already-active note keeps the channel on which it started so that changing the selector cannot strand its note.

A channel number is an identity tag in the MIDI stream. It does not create 16 independent MIDI outputs, 16 separate patterns, or automatically isolate instruments. To separate destinations, the downstream Patcher/instrument routing must support channel-aware filtering or mapping. If the same Event stream is connected to multiple instrument inputs without filtering, those instruments may all play the same notes.

## Current implementation boundary

Implemented in the product source:
- 20 independent FI composition MIDI destination buffers plus one dedicated percussion buffer.
- A configure-time JUCE 8.0.4 VST3 wrapper patch that exposes 21 named Event Output buses (FI Track 01–20 and FI Percussion).
- Each generated event is assigned to its matching VST3 Event.busIndex; the wrapper merges events in sample-offset order.
- One VST3 Event Input bus for host MIDI input, with MIDI channels 1–16 available per output bus.
- Selectable generated MIDI channel 1–16.
- Two optional stereo audio input buses (Main Input and Sidechain Input).
- Four stereo audio output buses (Main Output and Output 2–4).
- Standalone continues to use the normal JUCE MIDI callback; the multi-bus patch applies only to VST3.

Automated validation passed in Windows CI, including the native Steinberg SDK multi-bus probe and the production VST3 build. This proves the code and SDK-level bus topology, not FL Studio's real-world routing behavior.

Still not verified in FL Studio 20.7.2+:
- Enumeration and individual activation of all 21 production Event Output buses.
- Correct routing from each FI output bus to its selected instrument, without cross-talk.
- Save/reopen and transport lifecycle behavior for the 21-bus product in FL Studio and a second VST3 host.
- Native Patcher graph creation, cable placement, and a saved/reopened .fst preset.
- Automatic channel filtering for every FL native or third-party instrument.
- Independent per-output audio rendering or synthesis. The exposed audio buses are host connection points only.

The Patcher From FL Studio > Outputs > Events > Port N path described above is a separate MIDI Out-to-Patcher input bridge. It must not be presented as the routing mechanism for the plug-in's 21 VST3 Event Output buses.

## Official Image-Line references

- Patcher manual: https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/plugins/Patcher.htm
- MIDI Scripting API: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/midi_scripting.htm
- Channel Rack note/event recording and Patcher Event output: https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/channelrack.htm

## JUCE 8.0.4 VST3 event-bus constraint (verified against pinned source)

The current product uses JUCE 8.0.4's standard VST3 wrapper. In the pinned upstream file
`modules/juce_audio_plugin_client/juce_audio_plugin_client_VST3.cpp`, the
`getBusCount(kEvent, dir)` implementation returns exactly one event input bus
when MIDI input is enabled and exactly one event output bus when MIDI output is
enabled (lines 3059–3078 in JUCE tag 8.0.4). Its event-bus metadata accepts only
index 0 for each direction (lines 3132–3175). The compile-time
`JucePlugin_VSTNumMidiInputs/Outputs` values set the MIDI channel count of that
single bus; they do not create additional buses.

This project's CMake configuration enables MIDI input/output, and
`MadBoyPrakashAudioProcessor::processBlock` receives one `juce::MidiBuffer`
and appends FI-generated events to that buffer. Consequently, the present
VST3 build exposes one MIDI Event Input and one MIDI Event Output, each carrying
up to 16 MIDI channels. It does **not** expose 20 independent VST3 Event Output
Buses or 20 independently addressable FI track streams.

The 20-output VFX Script is a separate FL Studio Patcher-side pitch-zone router.
It can split one incoming event stream by note range into up to 20 Patcher
outputs, but that is not equivalent to 20 independent FI tracks: overlapping
zones are ambiguous, and each note is assigned by pitch rather than by its
originating FI slot. Do not describe it as a 20-track MIDI bus bridge.

### Engineering decision gate for true independent destinations

A future implementation must select and validate one of these architectures
before advertising independent slot routing:

1. **Native VST3 SDK wrapper/adapter:** implement multiple event output buses
   using Steinberg's VST3 SDK and preserve the existing JUCE processor/editor
   through a tested adapter. This requires a deliberate packaging, lifecycle,
   parameter/state, threading, and host-compatibility design; it is not a
   compile-definition-only change.
2. **Separate plugin instances / explicit host routing:** keep the standard
   JUCE wrapper and expose a documented per-instance or per-channel workflow.
   This is not equivalent to one plugin instance with 20 independent buses.
3. **Patcher-side router:** retain the 20-zone VFX router only as a pitch-range
   splitter, with that limitation clearly shown in the UI and documentation.

Before choosing option 1, build a minimal VST3 SDK multi-event-bus prototype
and verify bus enumeration, activation, event delivery, state restore, and
instrument routing in FL Studio 20.7.2+ and at least one independent VST3 host.
Do not infer FL Studio support from its 256 MIDI port numbers; MIDI ports and
VST3 Event Buses are different host concepts.

### Release acceptance wording

Until a multi-bus wrapper passes host tests, use this exact capability boundary:
**“One VST3 MIDI Event Output with 16 MIDI channels; optional Patcher pitch-zone
splitting is a separate host-side routing aid.”**
