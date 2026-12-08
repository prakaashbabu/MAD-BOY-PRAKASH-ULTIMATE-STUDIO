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

## Channel assignment and what it means

The MIDI Generation workspace offers MIDI channels 1–16. Generated note-on and matching note-off messages carry the selected channel; an already-active note keeps the channel on which it started so that changing the selector cannot strand its note.

A channel number is an identity tag in the MIDI stream. It does not create 16 independent MIDI outputs, 16 separate patterns, or automatically isolate instruments. To separate destinations, the downstream Patcher/instrument routing must support channel-aware filtering or mapping. If the same Event stream is connected to multiple instrument inputs without filtering, those instruments may all play the same notes.

## Current implementation boundary

Implemented:
- One generated MIDI event stream, sample-clocked by the plugin processor.
- MIDI input acceptance and generated MIDI output.
- Selectable generated MIDI channel 1–16.
- Two optional stereo audio input buses (Main Input and Sidechain Input).
- Four stereo audio output buses (Main Output and Output 2–4).

Not yet implemented or verified:
- Independent MIDI patterns/streams per instrument destination.
- 16 separately addressable MIDI output buses.
- Per-output audio rendering, processing, or internal instrument playback.
- A verified Patcher project/preset on the user's FL Studio 20.7.2 installation.
- Automatic channel filtering for every FL native or third-party instrument.

The exposed audio buses are host connection points only; they do not mean the plugin currently synthesizes or independently renders audio on those buses.

## Official Image-Line references

- Patcher manual: https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/plugins/Patcher.htm
- Channel Rack note/event recording and Patcher Event output: https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/channelrack.htm

Consult the manual for version-specific connector names and behavior.
