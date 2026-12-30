# Multi-role Arrangement Composer batch

This batch adds an offline deterministic arrangement generator as a separate proposal layer.

## Implemented in this batch
- Four editable MIDI role tracks: Main Melody, Bass, Harmony and Percussion Guide.
- Eight-section-capable arrangement map with contiguous section timing.
- BPM, root note, meter, bars-per-section, velocity and major/minor scale inputs.
- Distinct style grammars for Odia/Sambalpuri Folk, Indian Classical, Rock, Electronic and General.
- Bounded MIDI pitch, velocity, timing and channel validation.
- Unit tests for role count, section continuity, style distinction and bounds.

## Safety boundary
The generator returns a proposal object only. It does not mutate FI tracks, bypass BOSS-2 approval, claim culturally verified raga/tala knowledge, perform audio rendering, or replace the existing BOSS-1 report parser. The existing BOSS-1 -> BOSS-2 approval -> FI apply route remains authoritative.

## Remaining integration gates
- Wire proposal serialization into the BOSS-1 work report and BOSS-2 structured review.
- Convert approved role tracks into FI's dynamic track plan and note snapshots in one atomic apply.
- Connect the 40-pad UI and all section/track controls to the same FI project model.
- Add PDF compressed-stream/OCR and audio speech-transcription providers; do not label metadata-only inspection as transcription.
- Complete real FL Studio VST3 routing, Piano Roll editing/sync, persistence/migration, and Windows host smoke tests.


## Follow-up source integration (2026-12-29; not yet Windows-verified)

- BOSS-1 now serializes the four role tracks in the structured `ARRANGEMENT_ROLE_DATA_V1` report consumed by FI.
- BOSS-2 remains the approval authority; FI accepts the report only from an approved BOSS-1 task.
- FI splits the proposal's absolute note timeline into independent section note arrays, with note positions relative to each section. Applying the arrangement remains atomic and lock-aware.
- Older V1 reports without section metadata retain the legacy single-section interpretation.
- Arrangement generation accepts explicit key/root and recognized scale constraints. An unspecified scale is not silently treated as major; unrecognized raga/folk labels remain unconstrained rather than being fabricated as equal-tempered scales.
- The generator remains deterministic and is not a culturally authenticated raga/tala or regional-performance model.

Windows compilation, CoreTests, actual UI interaction and FL Studio host validation remain release gates.
