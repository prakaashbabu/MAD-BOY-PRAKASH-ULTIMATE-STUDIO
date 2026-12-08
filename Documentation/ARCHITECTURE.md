# Architecture – Stage 1

## Dependency direction
Plugin shell -> Core services and module contracts -> feature modules.
Feature modules should depend on stable interfaces, not on the editor implementation.

## Module lifecycle
1. Register module before audio starts.
2. `initialise()` performs non-real-time setup.
3. `prepare()` receives the transition into playback readiness.
4. `process()` is the audio/MIDI processing boundary.
5. `release()` releases prepared resources.

Do not allocate memory, perform file I/O, or block in a module's real-time `process()` method.

## State
`ConfigService` stores serializable key/value configuration in a `ValueTree`.
`PluginState` serializes it into the host's plugin state blob.

## Stage boundary
The plugin shell and module system are established here. The internal synthesizer,
sample engine, live MIDI audition routing, composition modules and full interface
are later-stage work.

## Stage 2 – interface foundation
The editor provides eight navigable workspaces: Overview, Composition, Rhythm,
Instruments, MIDI Tools, Library, AI Assist and Settings. Each workspace currently
exposes four clearly named preview controls with page-specific ranges, units,
tooltips and accessibility descriptions.

These controls are presentation scaffolding only. They do not yet alter the audio,
instrument, MIDI-generation, library or composition engines. Feature modules must
connect through the Core interfaces rather than coupling engine logic to editor widgets.

Workspace preview-control values are stored under stable `ui.page.<page>.control.<slot>`
configuration keys. The existing plugin-state serializer includes these values in the
host state blob, so the editor can restore the user's workspace settings when a project
or plugin state is reopened. This persistence does not imply audio-engine integration.

## Stage 3 – MIDI generation foundation
`StepMidiGenerator` is a sample-clocked 16-step MIDI phrase source behind the existing
`IMidiGenerator` interface. It supports tempo, root note, major/natural-minor scale,
a 16-step trigger mask, gate length, velocity and an enable switch. Parameters are
published through atomics so control changes do not require a lock in the generator's
audio-thread entry point.

The generator writes note-on and note-off events into a caller-owned `juce::MidiBuffer`
with block-relative sample positions. It is covered by tests for event timing, pitch,
velocity and the disabled state. This is the MIDI-generation core only: the UI controls
are not yet connected, and generated notes are not yet routed to an internal audition
synth. Internal instrument playback and mixer routing remain explicit follow-on work;
this stage does not use external FL Studio instruments as its audition engine.


### MIDI generator safety refinement

The sample-clocked step generator now sends an immediate note-off at the start of the next processing block when disabled while a generated note is active. This prevents a held/stuck note when the user stops generation. A core unit test covers the active-note release path. Internal instrument audition and mixer routing remain follow-on work; generated MIDI is not yet connected to the internal sound engine.
