# MAD BOY PRAKASH – FL Studio Routing Bridge (PoC)

## Scope

Optional FL Studio MIDI Controller Script proof-of-concept. It does not run inside the MAD BOY VST3 and does not edit the Patcher Map.

It can inspect selected Channel Rack channels, read channel/plugin names and current Mixer destinations, preview routing selected channels to the currently selected Mixer Track, and apply only the exact unchanged preview after a second explicit controller command. It creates an FL Studio undo-history point before applying and skips unsupported channel types.

It cannot create Patcher modules or Event/Audio cables, load/replace instruments, alter presets, or create Mixer tracks. If FL Studio fails during a setter call, the script attempts best-effort restoration; use Undo History to verify recovery.

## Compatibility and safety gate

FL Studio 20.7.2 introduced MIDI scripting and selectedChannel support. The current Image-Line API reference marks setTargetFxTrack as API version 28 and general.safeToEdit as API version 29. This PoC may therefore run in inspection-only mode on FL Studio 20.7.2: it reports selected instruments and destination but refuses routing edits unless the host exposes both functions. The script prints the detected API version. Do not bypass the safety gate. Full routing automation requires a host/API version exposing both functions and a real runtime test.

## Install (FL Studio 20.7.2 target; runtime test still required)

1. Back up the FL Studio project.
2. Open FL Studio's User data folder, then Settings/Hardware.
3. Create folder MAD BOY PRAKASH.
4. Copy device_MadBoyPrakash.py into that folder.
5. In Options > MIDI Settings, select MAD BOY PRAKASH - Routing Bridge (user) as controller type.
6. Connect a MIDI controller or virtual MIDI input and map two buttons to MIDI CC 20 and CC 21 on the input port assigned to this scripted device.
7. Select one or more Channel Rack instruments and select the destination Mixer Track.
8. Press CC 20. Read the preview in View > Script output.
9. If correct, press CC 21. Otherwise change selection/destination and preview again.

## Commands

| MIDI command | Action |
|---|---|
| CC 20 (value > 0) | Preview selected supported Channel Rack channels -> selected Mixer Track |
| CC 21 (value > 0) | Apply the exact still-valid preview |

The preview expires if selected channels, selected destination Mixer Track, or any source routing changes.

## Testing in FL Studio

- Confirm the script appears in MIDI Settings and Script output reports the MAD BOY loaded message.
- Verify CC 20 does not change the project.
- Verify CC 21 changes only previewed channels.
- Use FL Studio Undo once and confirm original Mixer destinations return.
- Test during playback; if general.safeToEdit() returns false, the script must refuse to edit.
- On APIs without setTargetFxTrack or safeToEdit, confirm the script stays in inspection-only mode.
- Test sampler, native generator, and third-party VST instrument channels.

Repository CI checks syntax and static safety expectations only. It cannot emulate FL Studio's embedded API. A passing CI run is not an FL Studio runtime test.

## Why controller buttons?

The official MIDI Scripting API is event-driven and documents callbacks such as OnControlChange. It does not document a general-purpose custom GUI/menu command for a controller script. This PoC therefore uses two explicit MIDI CC commands. A future MAD BOY UI integration requires a separately validated communication path.

## Patcher automation boundary

This PoC performs Channel Rack-to-Mixer assignment only. Automatic Patcher Routing remains the highest priority and Patcher Setup Assistant remains the fallback. Patcher Map graph automation is a separate proof gate.

## Official references

- https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/midi_scripting.htm
- https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/plugins/Patcher.htm
