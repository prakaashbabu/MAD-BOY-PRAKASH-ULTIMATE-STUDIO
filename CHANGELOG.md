# Changelog

## Stage 1 – foundation
- Established the JUCE 8 / CMake plugin shell and core module lifecycle.
- Added configuration, state persistence, logging and error reporting services.
- Added the Windows x64 VST3 and Standalone build workflow.

## Stage 2 – interface foundation
- Added eight navigable studio workspaces with a consistent dark interface.
- Added contextual help text, tooltips and accessibility descriptions for preview controls.
- Clarified which workspace elements are placeholders pending their engine stages.
- Added the blue/ice rotary control treatment with a moving illuminated indicator.

## Stage 2 – workspace state persistence
- Workspace control values are saved in the plugin configuration tree.
- Existing plugin-state serialization carries those values into the host state blob.
- Added a core test for restoring a saved workspace control value.

## Stage 3 – MIDI generation foundation
- Added a sample-clocked 16-step MIDI phrase generator behind IMidiGenerator.
- Added tempo, root note, major/minor scale, step mask, gate, velocity and enable parameters.
- Added tests for note-on/note-off timing, pitch, velocity and disabled operation.
- Internal synth audition, UI wiring and mixer routing remain follow-on integration tasks.


- MIDI generator safety: disabling generation now releases any active note immediately at the next processing block; added a regression test for the no-stuck-note path.


- Stage 3 integration: connected the sample-clocked step MIDI generator to the plugin processor's audio-block cycle, preserved incoming MIDI, exposed parameter accessors for the upcoming UI, and made generation default to disabled. Internal instrument rendering and mixer routing remain pending.


## Stage 3 – multi-point host I/O foundation
- Added two optional stereo audio input buses: Main Input and Sidechain Input.
- Added four stereo audio output buses: Main Output and Output 2–4; unused buses may be disabled by the host.
- Retained MIDI input acceptance and generated MIDI output.
- Updated MIDI workspace labels and status copy for FL Studio Patcher multi-destination routing.
- Documented the distinction between exposed I/O buses and the still-pending per-bus audio processing / host validation.


## Stage 3 – MIDI channel routing
- Added selectable MIDI output channel 1–16 to the step generator.
- Generated note-off events retain the channel used by their corresponding note-on.
- Added MIDI channel selection to the MIDI Generation workspace and a regression test.
- One MIDI event stream can be fanned out to multiple Patcher instrument nodes; independent per-destination patterns / MIDI buses remain future work.
