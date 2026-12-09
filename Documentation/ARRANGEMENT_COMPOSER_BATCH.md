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
