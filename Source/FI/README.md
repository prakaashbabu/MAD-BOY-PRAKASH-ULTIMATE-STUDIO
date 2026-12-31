# FI Office

FI is the single active composition-track system for MAD BOY PRAKASH Ultimate Studio. The approved replacement architecture is defined in [FI Dynamic Track Replacement](../../Documentation/FI_DYNAMIC_TRACK_REPLACEMENT.md).

## Authoritative model

- **FI Composition:** BOSS-2 allocates a dynamic number of composition tracks according to the composition plan.
- **Slot ceiling:** at most 20 FI slots total.
- **External Reference MIDI:** optional and consumes one FI slot when enabled.
- **Percussion:** a separate subsystem with exactly 40 pads in LOW, MID, HIGH and FX layers; percussion does not consume FI slots.
- **Slot invariant:** composition track count + optional external-reference slot <= 20.
- The current FI data model separates the 40 percussion pads from 20 composition slots and counts an external MIDI reference against the shared 20-slot ceiling. The legacy fixed 8-track MultiTrackArrangement remains connected to parts of the audio/editor path; complete cut-over and migration are still pending.

## Features to preserve in FI

Per-track mute, solo, lock, MIDI channel and instrument metadata, volume/pan, duplicate/replace, bounded history and undo. Re-create and re-generate requests remain routed through BOSS-2 to BOSS-1, and results are applied only after BOSS-2 approval.

## Migration requirements

Legacy fixed 8-track projects must be migrated without silently losing track data, section patterns, instrument assignments or performance settings. Preserve a recoverable source backup and provide a migration report for unsupported or over-limit data. Migration must be versioned and idempotent; never delete legacy data until the FI state is validated and saved.

## Implementation status (2026-12-31)

The current FI implementation has a 20-slot composition model, a separate 40-pad percussion model, bounded per-track history, approval-gated BOSS-1 work requests, schema-v2 persistence, and Standard MIDI File export with one tempo track plus one independent file track per active FI slot. External MIDI references are parsed before acceptance and revalidated during project restore. Windows CI has passed the current configure, build and automated test steps.

Still incomplete: the legacy fixed 8-track arrangement remains connected to the audio callback/editor; native multi-port VST3 MIDI routing is not implemented by the single current processor MIDI buffer; full BOSS-2 composition planning, reference alignment, sample audition/instrument loading, and end-to-end FL Studio acceptance remain pending. Do not treat this as a complete product cut-over.

## Dynamic FI slot implementation status

The FI data model separates the 40 percussion pads from composition slots. Composition tracks use IDs 0–19; selecting an external MIDI reference reserves one of the shared 20 slots, reducing composition capacity to 19. The workspace reflects the active reference mode after state restoration and returns to Vocal/Main Melody when an invalid external file is selected. FI state schema version 2 is written, and legacy FI state with percussion stored at track 0 is shifted into the new composition index range while preserving the pad array.

This remains a partial replacement: the legacy fixed 8-track MultiTrackArrangement is still connected to the audio callback and parts of the main editor. BOSS-2 composition planning, reference alignment, native multi-port VST3 MIDI routing, and full legacy-arrangement migration/removal remain pending.


### External MIDI reference validation

The FI external-reference slot accepts only readable Standard MIDI Files (.mid / .midi) with at least one parsed MIDI track. Files must be non-empty and no larger than 64 MiB. A renamed text file, truncated/corrupt MIDI file, missing file, or unsupported extension is rejected and FI falls back to the Vocal/Main Melody reference. The same validation is applied when restoring a saved project, so stale or corrupted paths do not remain active references.


### MIDI export metadata and workspace state

Each exported FI composition track now carries its FI track name as the Standard MIDI File track-name meta event (type 0x03), so DAWs can retain recognizable Bass/Lead/etc. labels on import. The FI workspace reference selector mirrors the current FI reference mode after load/refresh, and invalid selected files show a clear validation message instead of silently appearing accepted.


### FI mixer behavior in MIDI export

The FI Standard MIDI File exporter applies active track mute and solo rules: muted tracks are omitted, and when one or more active tracks are soloed only soloed tracks are exported. Each included track receives MIDI CC7 volume and CC10 pan events at the start, and note-on velocity is scaled by the FI track volume. This behavior is covered by automated MIDI parsing tests. These controls currently affect FI MIDI export; they are not yet a live FI audio mixer or a replacement for the legacy arrangement audio callback.


### FI workspace mixer controls

The FI workspace exposes per-track Volume (0–100%) and Pan (-100% to +100%) sliders. They update the selected FI track model immediately, are disabled for locked or inactive tracks, and refresh from the selected track without generating change callbacks. The mixer values, mute and solo state are persisted in FI project state. These workspace controls currently affect FI MIDI export via CC7/CC10 and velocity scaling; live audio mixing is still pending until the legacy arrangement path is migrated to FI execution.
