# FL Studio Automation Bridge – Feasibility and Design

## Decision

Use a two-layer automation strategy rather than pretending a normal VST3 can directly edit the Patcher Map:

1. **FL Studio MIDI Scripting companion (supported API):** a one-time user-installed controller script can inspect selected Channel Rack channels, read plugin names, rename channels, and assign their Mixer Track destinations using documented FL Studio functions.
2. **Patcher graph automation (separate proof gate):** Patcher module insertion and Event/Audio cable creation must use a separately validated Image-Line-supported mechanism or a verified generated Patcher preset. The MIDI scripting API does not document functions for creating Patcher modules or editing Patcher Map links.

The user remains in control of instrument selection. The bridge must never silently load, replace, or choose instruments.

## What the official MIDI Scripting API supports

Image-Line documents the MIDI Scripting API as an event-driven Python scripting environment hosted by FL Studio. No separate Python installation is required. A user script is installed under the FL Studio user data folder at `Documents\Image-Line\FL Studio\Settings\Hardware\<device-folder>\device_<name>.py` and selected in MIDI Settings > Controller type.

Documented API capabilities relevant to a future MAD BOY bridge include:

- Read the selected Channel Rack channel using `channels.channelNumber()`.
- Read channel count and channel names using `channels.channelCount()` and `channels.getChannelName()`.
- Read the instrument/plugin name using `plugins.getPluginName()`.
- Read a channel's current Mixer destination using `channels.getTargetFxTrack()`.
- Assign a channel to a Mixer Track using `channels.setTargetFxTrack()`.
- Rename the channel using `channels.setChannelName()`.
- Read and label Mixer Tracks using `mixer.getTrackName()` and `mixer.setTrackName()`.
- Create an undo history point using `general.saveUndo()`, and check `general.safeToEdit()` before edit operations.

The API also exposes channel selection, mute/solo, plugin parameter inspection, and Mixer routing functions. These are useful for a guided, reversible setup workflow.

## What is not documented

The published MIDI Scripting module list includes Playlist, Channels, Mixer, Patterns, Arrangement, UI, Transport, Device, Plugins, General and LaunchMapPages. It does not document a Patcher Map object model or functions to:

- Instantiate an arbitrary plugin module inside a Patcher Map.
- Activate a particular Patcher Event/Audio connector programmatically.
- Create, delete, or reconnect Patcher Event/Audio cables.
- Enumerate all internal modules and links in a Patcher instance.

Therefore, the companion script must not claim it can construct a complete Patcher graph through the MIDI Scripting API alone.

## Proposed user experience

### Phase A – 20 independent audio Mixer destinations

1. User manually adds and selects up to 20 desired instruments in the Channel Rack.
2. User selects the first destination Mixer Track.
3. The script previews one distinct consecutive Mixer Track per supported instrument, preserving selection order; unsupported channel types are skipped and do not consume a destination.
4. User confirms the exact mapping.
5. The script creates an undo point, checks that editing is safe, revalidates every instrument and original route, applies the mapping, and verifies each resulting route.
6. If any route fails, already changed routes are restored and verified; FL Studio Undo remains available.

This provides 20 separate downstream audio Mixer destinations for selected Channel Rack instruments. It does **not** create 20 independent MIDI output streams from the VST3, nor does it create Patcher Map modules or cables.

This phase is not Patcher Map graph editing. It can reduce repetitive host setup where ordinary Channel Rack instruments are used.

### Phase B – Patcher graph setup

1. User selects the instruments to be hosted inside Patcher.
2. MAD BOY prepares a compatible routing template or generated preset only after its format has been validated.
3. User imports/applies the template, or a supported companion workflow applies it with explicit confirmation.
4. A verification screen checks that every selected instrument has the expected Event input and Audio return path.
5. If graph creation cannot be safely automated, the retained Patcher Setup Assistant shows the exact manual connection plan.

## Safety and compatibility requirements

- Never overwrite an existing instrument preset or replace a user-selected plugin.
- Never alter unrelated Mixer routing.
- Preview all proposed changes and require confirmation.
- Create an undo point before host edits.
- Check the FL Studio scripting API version and function availability before using optional calls.
- Treat the user's FL Studio 20.7.2 as the initial compatibility target.
- Keep the script optional; the MIDI generator must continue working if the script is not installed.
- No blind mouse/keyboard automation as the only implementation.
- Runtime validation in FL Studio 20.7.2 is required before declaring the bridge or Patcher graph automation complete.

## Proof-of-concept acceptance tests

- Script loads and displays its controller name in MIDI Settings.
- Selected Channel Rack channels are enumerated without changing selection.
- Plugin names and current Mixer destinations are reported accurately.
- Preview mode makes no project changes.
- Confirmed routing updates only selected channels and maps up to 20 instruments to distinct consecutive Mixer destinations.
- Undo restores the original routing and labels.
- Unsupported channel types are skipped with a clear explanation.
- Patcher graph editing is reported as unsupported unless a separate validated mechanism passes its own tests.

## Official references

- MIDI Scripting API: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/midi_scripting.htm
- Patcher manual: https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/plugins/Patcher.htm


## Available file-based MIDI round-trip

The current FI workspace already provides a practical, manual route to the native FL Studio Piano Roll without pretending that the VST3 can control the host editor directly:

1. In FI, select the composition track and choose **EXPORT MIDI**. Use **EXPORT ALL** when a multi-track handoff is needed.
2. Import the resulting Standard MIDI file into FL Studio and edit the notes in FL Studio's native Piano Roll.
3. Export the edited MIDI from FL Studio as a Standard MIDI file.
4. Back in FI, change the reference selector to **EXTERNAL MIDI**, choose the edited file, and select the intended source track in the MIDI source-track selector.
5. Select the FI destination track and choose **IMPORT MIDI → TRACK**. The current action replaces that FI track's note content; the target track must be unlocked. Repeat for other source tracks when returning a multi-track arrangement.

The import action now reports the actual selected source-track number in its status message rather than always displaying “track 1”.

### Important behavior and limits

- This is a file-based, user-triggered round-trip. It is not live sync, automatic polling, or a direct “send to native Piano Roll” command from inside the VST3.
- The FI importer reads one MIDI source track per import action. A multi-track file can be reused to import each source track into its matching FI destination.
- Import replaces the selected FI track's notes in the current section. Save a project version or use FI history before replacing valuable work.
- FI converts PPQ-timed MIDI note positions into beat-based notes. SMPTE-timed MIDI files are rejected; tempo inference, audio time-stretching, and automatic tempo-map reconciliation are not performed by this import path.
- This workflow is the supported fallback until a host-supported live communication mechanism is implemented and verified in FL Studio 20.7.2. AUTO SYNC and SYNC NOW are not implemented by the current controller script.
- The controller script still only performs the separately documented Channel Rack-to-Mixer helper operation. It does not read or write Piano Roll notes and does not create Patcher Map cables.



The FI MIDI exporter writes each composition track's name as Standard MIDI track-name metadata; the percussion lane is labelled `FI Percussion (GM Channel 10)`. This keeps the exported multi-track file easier to identify after import into a DAW. Automated tests verify the metadata names as well as the separate composition-track count.


## Patcher 20-zone Event router (VFX Script)

The repository supplies PatcherTemplates/MBP_20_Zone_Event_Router.py, an Image-Line VFX Script using the documented vfx.Voice.output 0-based output selector. It routes notes into 20 separate Patcher Event outputs by configurable MIDI-note ranges. This is a native VFX Script module, not 20 VST3 event buses or arbitrary per-FI-track routing.

Setup in FL Studio:
1. Add VFX Script inside a Patcher Map and load the supplied script in its Script tab.
2. Compile it and set the 20 Slot Low/High ranges.
3. Right-click the VFX Script module and activate Event outputs 1–20.
4. Connect each output to the corresponding user-loaded instrument module. Load instruments manually; the script does not instantiate plugins or create Patcher cables automatically.
5. Save the Patcher preset from FL Studio itself. MAD BOY does not synthesize or guess the binary .fst serialization.

The VFX router uses pitch zones. It is not a replacement for 20 independent MIDI streams from the JUCE VST3 wrapper.
