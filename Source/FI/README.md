# FI Office

FI is the single active composition-track system for MAD BOY PRAKASH Ultimate Studio. The approved replacement architecture is defined in [FI Dynamic Track Replacement](../../Documentation/FI_DYNAMIC_TRACK_REPLACEMENT.md).

## Authoritative model

- **FI Composition:** BOSS-2 allocates a dynamic number of composition tracks according to the composition plan.
- **Slot ceiling:** at most 20 FI slots total.
- **External Reference MIDI:** optional and consumes one FI slot when enabled.
- **Percussion:** a separate subsystem with exactly 40 pads in LOW, MID, HIGH and FX layers; percussion does not consume FI slots.
- **Slot invariant:** composition track count + optional external-reference slot <= 20.
- The old fixed 8-track arrangement is being retired as an active system. It must not run in parallel with FI Composition. Legacy code may remain only as a read-only migration adapter until migration coverage is complete.

## Features to preserve in FI

Per-track mute, solo, lock, MIDI channel and instrument metadata, volume/pan, duplicate/replace, bounded history and undo. Re-create and re-generate requests remain routed through BOSS-2 to BOSS-1, and results are applied only after BOSS-2 approval.

## Migration requirements

Legacy fixed 8-track projects must be migrated without silently losing track data, section patterns, instrument assignments or performance settings. Preserve a recoverable source backup and provide a migration report for unsupported or over-limit data. Migration must be versioned and idempotent; never delete legacy data until the FI state is validated and saved.

## Implementation status (2026-12-09)

The existing code has not yet completed this cutover:
- FITrackOffice still models percussion as track ID 0 inside its 20-track array.
- External MIDI is currently stored as a reference path/mode, not as a slot-counted reference lane.
- The legacy MultiTrackArrangement still contains a fixed 8-track model and is still called by the audio callback and editor.
- Legacy arrangement state is still serialized alongside FI state.
- The current BOSS-1 worker does not yet produce a generated MIDI note sequence; external MIDI parsing/alignment is also incomplete.

These are known replacement tasks, not completed features. Do not describe the new architecture as implemented until the data model, audio path, UI, migration, and tests have all been cut over.


## Dynamic FI slot implementation status

The first code cut-over now separates the 40 percussion pads from composition slots. Composition tracks use IDs 0–19 and are counted independently; selecting an external MIDI reference reserves one of the shared 20 slots, reducing composition capacity to 19. The FI workspace now labels composition slots and applies the same capacity rule. FI state schema version 2 is written, and the previous FI layout (percussion stored at track 0) is shifted into the new composition index range while preserving the 40-pad array.

This is a partial implementation, not the final replacement: the legacy fixed 8-track MultiTrackArrangement is still connected to the audio callback and parts of the main editor. BOSS-2 composition planning, external MIDI parsing/alignment, and the full legacy-arrangement migration/removal remain pending. A Windows build/test run is required before treating this code cut-over as validated.


### External MIDI reference validation

The FI external-reference slot accepts only readable Standard MIDI Files (.mid / .midi) with at least one parsed MIDI track. Files must be non-empty and no larger than 64 MiB. A renamed text file, truncated/corrupt MIDI file, missing file, or unsupported extension is rejected and FI falls back to the Vocal/Main Melody reference. The same validation is applied when restoring a saved project, so stale or corrupted paths do not remain active references.
