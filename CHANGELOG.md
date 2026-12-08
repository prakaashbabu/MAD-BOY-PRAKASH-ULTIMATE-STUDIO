# Changelog

## Stage 1 – foundation
- Established the JUCE 8 / CMake plugin shell and core module lifecycle.
- Added configuration, state persistence, logging and error reporting services.
- Added the Windows x64 VST3 and Standalone build workflow.

## Stage 2 – interface foundation
- Added eight navigable studio workspaces with a consistent dark interface.
- Added contextual help text, tooltips and accessibility descriptions for preview controls.
- Added the blue/ice rotary control treatment with a moving illuminated indicator.
- Workspace preview values are stored in plugin state; most non-MIDI workspace controls remain presentation scaffolding.

## Stage 3 – MIDI generation foundation
- Added a sample-clocked 16-step MIDI phrase generator.
- Added tempo, root note, major/minor scale, step mask, gate, velocity and enable parameters.
- Connected generated MIDI events to the plugin processor while preserving incoming host MIDI.
- Added immediate active-note release when generation is disabled.
- Added selectable MIDI output channel 1–16; matching note-off events retain their note-on channel.

## Stage 3 – multi-point host I/O
- Added two optional stereo audio input buses: Main Input and Sidechain Input.
- Added four stereo audio output buses: Main Output and Output 2–4.
- Retained MIDI input acceptance and one generated MIDI event stream.
- Clarified that exposed audio buses are host connection points, not completed audio rendering paths.

## Stage 3 – Patcher routing documentation
- Added a practical FL Studio Patcher multi-instrument MIDI routing guide.
- Documented green Event links for note/MIDI data and yellow Audio links for sound.
- Documented channel identity, stream fan-out behavior, and the need for downstream channel-aware filtering when separating destinations.
- Explicitly recorded unimplemented work: independent destination patterns, multiple independent MIDI buses, per-output audio processing, and runtime verification in FL Studio 20.7.2.
- Added the two-level Patcher workflow requirement: automatic routing after the user selects instruments is highest priority; the Patcher Setup Assistant remains as the fallback.
- Recorded the VST3 host-control limitation and the need to validate a supported companion/preset-based automation path before claiming automatic graph creation.

## Performance and CPU workflow foundation
- Added a persistent LOW CPU MODE switch to Preferences.
- LOW CPU MODE currently suppresses decorative panel glow in this plugin's UI; it does not claim to manage external FL Studio/Patcher instruments.
- Added a practical FL Studio/Patcher performance guide covering Patcher module CPU inspection, multithreading, Smart Disable cautions, and host-side optimization.
- Recorded the boundary between implemented UI optimization and future host-aware routing/load management.


## FL Studio automation bridge feasibility
- Added a supported companion-bridge design based on Image-Line MIDI Scripting API.
- Documented supported Channel Rack inspection, plugin-name lookup, channel naming, Mixer routing, Mixer labels and undo points.
- Explicitly separated those supported host operations from Patcher Map graph editing, which is not exposed by the documented MIDI Scripting API.
- Added proof-of-concept and safety acceptance tests; Patcher graph automation remains unverified until tested in FL Studio 20.7.2.
