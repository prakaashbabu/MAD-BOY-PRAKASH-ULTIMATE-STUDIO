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

The exact Event connector availability depends on the plugin wrapper and host integration. The current project has not been tested inside the user's FL Studio installation; treat the connector visibility check in step 4 as a required compatibility test, not a guaranteed result.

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

Implemented:
- One generated MIDI output stream, sample-clocked by the plugin processor. All 20 logical FI tracks and percussion pads are merged into it.
- MIDI input acceptance and generated MIDI output.
- Selectable MIDI channel 1–16; channels are event attributes, not separate output ports.
- Two optional stereo audio input buses (Main Input and Sidechain Input).
- Exactly one stereo audio output bus (Main Output).

Not yet implemented or verified:
- Twenty independently addressable host MIDI destinations. The plugin intentionally exposes one merged MIDI output; channels 1–16 are tags within that stream, not separate ports.
- Per-output audio rendering, processing, or internal instrument playback.
- A verified Patcher project/preset on the user's FL Studio 20.7.2 installation.
- Automatic channel filtering for every FL native or third-party instrument.
- Automatic Patcher graph creation from inside the VST3. The manifest remains a logical routing plan, not a native `.fst` preset.
- A verified companion controller script or generated Patcher preset workflow.

The single stereo audio output is a host connection point; it does not mean the plugin currently synthesizes audio through arbitrary FL Studio instruments.

## Official Image-Line references

- Patcher manual: https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/plugins/Patcher.htm
- MIDI Scripting API: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/midi_scripting.htm
- Channel Rack note/event recording and Patcher Event output: https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/channelrack.htm
