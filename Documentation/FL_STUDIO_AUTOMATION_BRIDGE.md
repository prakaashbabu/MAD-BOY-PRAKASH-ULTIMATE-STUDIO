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

### Phase A – safe Channel Rack / Mixer helper

1. User manually adds and selects the desired instruments in the Channel Rack.
2. User invokes MAD BOY's setup command from its controller-script device.
3. The script scans selected channels and reports their channel/plugin names.
4. MAD BOY proposes destination names and Mixer Track assignments.
5. User previews and confirms the changes.
6. The script creates an undo point, checks that editing is safe, applies only the confirmed channel-to-Mixer routing/labels, and reports any unsupported channel.
7. User can undo the operation in FL Studio.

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
- Confirmed routing updates only selected channels and only intended Mixer destinations.
- Undo restores the original routing and labels.
- Unsupported channel types are skipped with a clear explanation.
- Patcher graph editing is reported as unsupported unless a separate validated mechanism passes its own tests.

## Official references

- MIDI Scripting API: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/midi_scripting.htm
- Patcher manual: https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/plugins/Patcher.htm
