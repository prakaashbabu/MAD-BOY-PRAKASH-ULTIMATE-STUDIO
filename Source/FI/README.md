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

## Implementation status (2026-12-28)

The FI composition model and active MIDI path have been cut over from the legacy fixed arrangement:
- FI owns up to 20 composition slots; an external MIDI reference reserves one slot, leaving up to 19 composition tracks.
- Percussion is separate: exactly 40 pads across LOW, MID, HIGH and FX; it does not consume composition slots.
- The audio callback generates from FIRealtimeEngine/FI snapshots. MultiTrackArrangement is retained for legacy project-state compatibility and one-time migration when a saved project has no FI state; it is not the active audio generator.
- Legacy arrangement state is still read and written as a compatibility snapshot. Removing that compatibility layer requires migration/restore coverage and a deliberate state-version transition; do not delete it prematurely.
- BOSS-1 creates deterministic offline MIDI-note and arrangement-role proposals. FI parses the correlated report and applies it only after BOSS-2 approval.
- External MIDI files can be enumerated by source track and imported into an unlocked FI composition track as beat-based notes. SMPTE-timed files and unmatched note events are rejected rather than guessed.
- FI state persistence, eight-section note banks, track history/undo, MIDI export, and the 40-pad percussion subsystem have automated coverage.

Remaining product work is still material: broaden legacy migration/rollback coverage and retire compatibility serialization safely; finish comprehensive UI-to-engine wiring outside FI; deepen BOSS-3 beyond descriptive MIDI pitch/onset statistics into validated pitch/rhythm/tala analysis; and verify the supported FL Studio companion-script/Patcher workflow in FL Studio 20.7.2. The MIDI importer currently targets one selected source track per import operation. Windows CI is required for each integration batch, and user-PC/FL Studio validation remains a final consolidated test.
