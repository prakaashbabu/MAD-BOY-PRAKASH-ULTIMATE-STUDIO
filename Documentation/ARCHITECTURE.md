# Architecture – MAD BOY PRAKASH – ULTIMATE STUDIO

## Dependency direction
Plugin shell -> Core services and module contracts -> feature modules.
Feature modules depend on stable interfaces, not on editor implementation.

## Module lifecycle
1. Register modules before audio starts.
2. `initialise()` performs non-real-time setup.
3. `prepare()` handles playback preparation.
4. `process()` is the audio/MIDI processing boundary.
5. `release()` releases prepared resources.

Do not allocate memory, perform file I/O, or block in a module's real-time `process()` method.

## State
`ConfigService` stores serializable key/value configuration in a `ValueTree`.
`PluginState` serializes it into the host's plugin state blob.

## Product sound architecture
MAD BOY PRAKASH is a MIDI composition and generation workstation, not a synthesizer or sample player. It does not ship its own instrument sound engine. Generated MIDI is intended to drive instruments already available in FL Studio and compatible third-party VST instruments. FL Studio Patcher is the intended multi-instrument event/audio routing layer.

## Stage 2 – interface foundation
The editor provides eight workspaces: Overview, Composition, Rhythm, Instruments, MIDI Tools, Library, AI Assist and Settings. Many non-MIDI workspace controls remain presentation scaffolding; they do not yet alter the corresponding composition, rhythm, library or AI engines.

Workspace preview-control values are stored under stable `ui.page.<page>.control.<slot>` keys and included in the plugin state blob. Persistence does not imply that a preview control is connected to a feature engine.

## Stage 3 – MIDI generation
`StepMidiGenerator` is a sample-clocked 16-step MIDI phrase source behind the existing `IMidiGenerator` interface. It supports tempo, root note, major/natural-minor scale, a 16-step trigger mask, gate length, velocity, enable state and MIDI channel 1–16.

The generator writes note-on and note-off events into a caller-owned `juce::MidiBuffer` with block-relative sample positions. Parameters are published through atomics. The plugin processor preserves incoming host MIDI and appends generated events only when generation is enabled. Generation defaults to disabled.

When generation is disabled while a generated note is active, the generator sends an immediate note-off at the next processing block. The active note remembers its start channel so changing the channel selector cannot send its note-off on a different channel.

## Multi-point host I/O
The plugin exposes:
- Optional stereo Main Input and Sidechain Input buses.
- Stereo Main Output plus optional Output 2, Output 3 and Output 4 buses.
- MIDI input acceptance and one generated MIDI event stream.

Hosts may disable unused optional audio buses; enabled buses support mono or stereo layouts. These are exposed host connection points only. Per-output audio processing/rendering and instrument sound generation are not implemented.

## Multi-instrument routing via Patcher
Patcher is the intended routing layer. Image-Line documents green Event links for note/MIDI data and yellow Audio links for sound. Patcher supports activating additional plugin inputs/outputs and connecting compatible nodes. Refer to `Documentation/FL_STUDIO_PATCHER_ROUTING.md` for the practical setup and limitations.

The generator currently produces one MIDI event stream. FI composition notes are the active source for the FIRealtimeEngine. External Standard MIDI files can be imported one source track at a time into an FI composition track after source-track selection. That stream can be fanned out to multiple compatible instrument Event inputs. If the stream is connected to multiple instruments without channel-aware filtering, they may all receive the same notes.

The MIDI channel selector assigns channel identity; it does not create separate output ports or independent patterns. Independent per-destination generators, multiple separately addressable MIDI output buses, and automatic channel isolation are future work.

## Patcher automation priorities
Two complementary workflows are requirements and must both remain in scope:

1. **Automatic Patcher Routing – highest priority:** the user manually selects the FL Studio native/third-party instruments; MAD BOY should automate as much routing setup as a supported host integration safely allows, including MIDI Event links, audio returns, destination labels and reusable setup. Avoid overwriting existing patches and provide preview, confirmation and recovery.
2. **Patcher Setup Assistant – retained fallback:** if full graph automation is not supported, guide the user through setup, identify missing connections, display the routing plan/checklist and help save a reusable Patcher preset.

A normal VST3 plugin has no standard API for arbitrary control of FL Studio's project, plugin picker, instrument instantiation or Patcher graph. The companion MIDI Scripting API can inspect selected Channel Rack channels, identify plugin names, rename channels and route channels to Mixer Tracks, but it does not document Patcher Map graph editing. Use this supported companion bridge for the Channel Rack/Mixer portion while a separate proof gate investigates Image-Line-supported Patcher graph integration or validated generated/importable presets. See `Documentation/FL_STUDIO_AUTOMATION_BRIDGE.md`. Validate all host operations in FL Studio 20.7.2 before release claims.

## Verification boundary
CI verifies compilation and automated core tests. It does not verify runtime routing inside the user's FL Studio 20.7.2 installation. Patcher connector visibility, channel filtering, and audio return paths must be tested in that host before they are described as verified.

## Performance profile and LOW CPU Mode

The Preferences workspace stores a `performance.lowCpuMode` boolean in the existing plugin configuration/state. When enabled, the editor suppresses the StudioPage panel's decorative glow treatment. This is a small, local UI optimization only; it does not throttle the host, change audio settings, suspend external instruments, or alter MIDI event timing.

External instrument load is managed in FL Studio/Patcher. Use Patcher's Performance display to identify expensive modules and review FL Studio's multithread and Smart Disable settings with care. See `Documentation/LOW_CPU_MODE.md` for the practical guide and the current implementation boundary.


## FL Studio automation bridge

The preferred Patcher workflow now has a documented companion-bridge layer. Image-Line's MIDI Scripting API supports selected Channel Rack channel inspection, plugin-name lookup, channel renaming, channel-to-Mixer routing, Mixer Track labels and undo history points. This may automate Channel Rack/Mixer preparation after the user selects instruments.

The published MIDI Scripting API does not document a Patcher Map object model or functions for inserting arbitrary modules and creating Event/Audio cables. Full Patcher graph automation therefore remains behind a proof gate: validate an Image-Line-supported integration or generated/importable Patcher preset in FL Studio 20.7.2. The supported companion script is statically validated in CI, but this is not a substitute for runtime verification in the user's host. Keep Patcher Setup Assistant as the fallback. See `Documentation/FL_STUDIO_AUTOMATION_BRIDGE.md`.


## FI Office integration
The FI Office under `Source/FI` owns up to 20 composition slots; the optional External MIDI reference reserves one slot. Percussion is independent and consists of exactly 40 pads across LOW/MID/HIGH/FX. FI exposes per-track mute/solo/lock, MIDI-channel and instrument-label routing, duplicate/replace, bounded version history and undo. BOSS-1 prepares deterministic offline MIDI-note and arrangement-role proposals; FI applies correlated note reports only after BOSS-2 approval. Invalid results leave existing note data untouched.

The FI workspace provides a source-track selector and imports one selected Standard MIDI track into the selected unlocked FI track. The importer converts PPQ ticks to beat positions and rejects SMPTE timing or unmatched notes. MultiTrackArrangement remains only as a compatibility state reader/writer and legacy-project migration source; FIRealtimeEngine is the active audio-callback MIDI source. The compatibility snapshot is not yet retired. FL Studio instrument loading and arbitrary Patcher graph editing remain outside the supported automation boundary.
