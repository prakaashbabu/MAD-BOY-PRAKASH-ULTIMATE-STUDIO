# FI + BOSS Office Integration Audit

Audit baseline: branch \`fi-chamber-migration\`, source HEAD \`1367c7910ca9bb9feda5187f6b79740d59f67a93\`.
This document records source inspection and the next acceptance gates. It does not claim a successful build or a complete product release.

## Confirmed implementation foundations

- FI has a 20-slot composition/reference budget, 40 percussion pads in four layers, eight section selectors, a basic click-to-edit Piano Roll, per-track note history, and selected/all-track MIDI export.
- The live MIDI callback uses FI's snapshot/realtime path; the old fixed eight-track arrangement is not the active MIDI callback path.
- BOSS-1 can create deterministic melody proposals and a four-role arrangement report (melody, bass, chords, percussion guide).
- BOSS-2 supports task delegation, prerequisites, priorities, report collection, approval/revision, retry, reassignment, cancellation, decision logging and snapshot recovery.
- BOSS-3 supports MIDI structure inspection, bounded text ingestion, best-effort uncompressed PDF literal extraction and audio metadata inspection.
- Chamber Assistant supports a remembered custom root, BOSS1/BOSS2/BOSS3/Shared folders, safe text file operations, import/export and a first-launch folder chooser.
- Hindi, Odia and Sambalpuri curriculum JSON is embedded for offline reference.

## Defects identified in the previous uploaded revision

1. Windows build #323 failed in \`ResearchEvidenceLedger.cpp\`: \`juce::SHA256\` was unavailable because the JUCE cryptography module was not linked.
2. \`OfficeMusicIntegrationTests.cpp\` called \`FITrackOffice::applyApprovedArrangementReport()\`, but the declaration and implementation were absent. The test stage had not run because the plug-in build failed first.
3. External reference selection accepted any file with a \`.mid\` extension without parsing it as a Standard MIDI File.
4. BOSS-3's evidence ledger existed but the normal ingestion command path did not append source records.

## Integration work in this batch

- Register JUCE cryptography for the plug-in and CoreTests targets.
- Add approval-gated, validated, four-role report parsing and atomic FI application with locked-track protection and rollback.
- Parse external reference files before reserving a slot; reject invalid MIDI and fall back to Vocal/Main Melody.
- Update reference tests to use real MIDI fixtures.
- Wire BOSS-3 source intake to the Chamber Assistant's BOSS3 evidence ledger and add an end-to-end ledger assertion.

These changes are uploaded as source only; they remain unverified until the user runs Windows Actions. No Actions run is started by this audit.

## Remaining acceptance gates

### FI
- Add user-visible per-pad editing for lock, velocity, step mask and layer; the current pad grid primarily toggles enable state.
- Exercise all 20-slot/reference boundaries, project save/restore, snapshot contention and realtime overflow on Windows.
- Complete versioned, backed-up, idempotent migration of legacy eight-track project state; remove legacy-state writes from new project saves after migration compatibility is proven.
- Confirm section-specific note/arrangement behavior, not only step-pattern section switching.
- Connect external reference MIDI content to composition alignment/analysis; current validated reference selection reserves the slot and records its path.

### BOSS Office
- Add a full BOSS-2 dashboard for creating work orders, inspecting reports, approving/revising/retrying/cancelling tasks and applying approved arrangement results.
- Supply a concrete offline PDF/OCR and audio speech-to-text backend. The current provider interface is an extension point only; no OCR or ASR engine/model is bundled.
- Add music-audio analysis for pitch, rhythm and performance; speech transcription alone does not perform music analysis.
- Connect evidence review decisions to ledger review events and test restart/recovery with source evidence.

### Release
- Run the Windows x64 VST3/Standalone build and CoreTests.
- Verify the VST3 in FL Studio 20+ with actual host transport and MIDI routing.
- Verify the Standalone executable and package ZIP.
- Do not call the product complete until these gates are demonstrated by green CI and host smoke testing.
