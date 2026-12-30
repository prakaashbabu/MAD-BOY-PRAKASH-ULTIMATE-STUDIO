# FI Dynamic Track Replacement (Authoritative)

Status: approved architecture; implementation work must follow this document.

## Replacement rule

The FI dynamic composition model fully replaces the legacy fixed 8-track arrangement. Do not expand the old eight tracks to twenty, retain both systems as active models, or expose the old fixed-track UI as a parallel workflow. Legacy arrangement code may remain only as an isolated, read-only migration adapter until migration coverage is complete; it must not generate MIDI, own current project state, or be user-editable.

## Three independent concepts

1. **Percussion** is a separate subsystem with exactly 40 configurable pads, grouped into LOW, MID, HIGH and FX layers. Percussion is never counted against the FI composition slot limit.
2. **FI Composition** contains a BOSS-2-selected dynamic number of composition tracks. BOSS-2 determines the number and each track's role from the current composition brief, musical rules, reference material and arrangement needs. The count may differ between projects and must never exceed the available slot budget.
3. **External Reference MIDI** is optional. When enabled, it occupies one of the 20 FI slots. When disabled, it consumes no slot. It is a reference/input lane, not a generated composition track.

## Slot invariant

`compositionTrackCount + (externalReferenceEnabled ? 1 : 0) <= 20`

Percussion pads are outside this equation. The implementation must reject any state or BOSS-2 plan that violates the invariant. Slot allocation and track creation must be atomic so a failed plan cannot leave a partially updated project.

## BOSS-2 authority

- BOSS-2 is the sole authority that proposes and approves the composition track count and track roles.
- BOSS-1 executes only the approved per-track work plan.
- BOSS-3 supplies research/knowledge inputs; it does not allocate slots or directly mutate tracks.
- Manual UI operations may request a new plan or edit permitted track properties, but must not bypass BOSS-2's composition allocation authority.
- Existing useful features are retained in the new model where applicable: mute, solo, lock, duplicate/replace, undo/history, MIDI channel/instrument labels, volume/pan, per-track work requests and approval-gated note replacement.

## Legacy project migration

- Detect the legacy fixed 8-track schema by its old arrangement keys/version.
- Read legacy tracks in their original order and preserve names, instrument labels, MIDI parameters/patterns, mute/solo/lock, volume/pan, section lengths and section pattern masks where present.
- Convert valid legacy musical tracks into FI Composition tracks. The legacy percussion lane must be migrated into the separate percussion subsystem/pad mapping when its data can be represented; otherwise preserve its source data in a migration backup and report what could not be converted.
- If an external MIDI reference is present, migrate it as the optional reference lane and count it toward the 20-slot limit.
- If migrated composition tracks plus the optional reference exceed 20, do not silently discard data. Keep the original legacy payload in a recoverable backup and require a deterministic, user-visible conflict resolution/migration report.
- Migration must be idempotent: loading and saving an already migrated project must not migrate it again.
- Never delete legacy data until the new FI state has been validated and successfully saved. Keep a schema version and migration-complete marker.

## Removal of the parallel legacy system

After migration tests pass:
- Remove fixed 8-track controls and labels from the active UI.
- Remove legacy arrangement MIDI generation from the audio callback.
- Stop writing legacy arrangement state for new projects.
- Keep only the minimal legacy reader needed for old project migration; remove it only when backward compatibility is intentionally dropped.

## Required validation

- Composition count ranges from 0 to 20 without external reference, and 0 to 19 with external reference.
- Exactly 40 percussion pads remain available regardless of composition track count.
- Adding/removing external reference updates the slot budget safely.
- BOSS-2 plans at the boundary (20 tracks; 19 + reference) are accepted; over-limit plans are rejected without mutation.
- Legacy 8-track projects migrate with all supported properties preserved.
- Migration backup and report cover unsupported or over-limit legacy data.
- Repeated migration is a no-op.
- No legacy fixed 8-track generator/UI remains active after cutover.
- Build and unit tests pass before the migration adapter or old implementation is removed.
