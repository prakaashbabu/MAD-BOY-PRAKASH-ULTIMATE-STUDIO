# FI + BOSS Office Integration Audit

Audit baseline: branch \`fi-chamber-migration\`, source HEAD \`1367c7910ca9bb9feda5187f6b79740d59f67a93\`.
This document records source inspection and the next acceptance gates. It does not claim a successful build or a complete product release.

## Confirmed implementation foundations

- FI has a 20-slot composition/reference budget, 40 percussion pads in four layers, eight section selectors, a basic click-to-edit Piano Roll, per-track note history, and selected/all-track MIDI export.
- The live MIDI callback uses FI's snapshot/realtime path; the old fixed eight-track arrangement is not the active MIDI callback path.
- BOSS-1 can create deterministic melody proposals and a four-role arrangement report (melody, bass, chords, percussion guide).
- BOSS-2 supports task delegation, prerequisites, priorities, report collection, approval/revision, retry, reassignment, cancellation, decision logging and snapshot recovery.
- BOSS-3 supports MIDI structure inspection, bounded text ingestion, local Poppler PDF text extraction, optional Poppler/Tesseract scanned-page OCR and local whisper.cpp speech-to-text when configured.
- Chamber Assistant supports a remembered custom root, BOSS1/BOSS2/BOSS3/Shared folders, safe text file operations, import/export and a first-launch folder chooser. Its import/export file-size ceiling now matches the shared 400 MiB intake limit.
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
- Verify the new per-pad editor controls for lock, velocity, step mask and layer in the actual Windows UI.
- Exercise all 20-slot/reference boundaries, project save/restore, snapshot contention and realtime overflow on Windows.
- Complete versioned, backed-up, idempotent migration of legacy eight-track project state; remove legacy-state writes from new project saves after migration compatibility is proven.
- Confirm section-specific note/arrangement behavior, not only step-pattern section switching.
- Add music-audio analysis for pitch, rhythm and performance; speech transcription alone does not perform music analysis.
- Complete representative legacy FL project fixtures and prove idempotent, backed-up migration; current compatibility migration still needs real-world files.
- Implement section-specific note/arrangement data (the current section model primarily switches realtime step masks).
- Parse and align the selected external MIDI reference with FI composition notes; current behavior validates and reserves the reference.
- Add Chamber Assistant whole-project backup/restore manifests and interrupted-restore recovery.
- Upgrade BOSS-1 beyond deterministic seed patterns into a professionally validated style/raga/tala-aware composition engine; the current generated MIDI is a proposal, not a trained or culturally authenticated model.

### BOSS Office
- Verify the new BOSS-2 dashboard for work-order creation, report inspection, approve/revise/retry/cancel/status actions and approved arrangement application.
- Install and exercise Poppler, Tesseract language packs and whisper.cpp model weights on the target Windows PC; these are external prerequisites and are not bundled.
- Add music-audio analysis for pitch, rhythm and performance; speech transcription alone does not perform music analysis.
- Test evidence ledger review-decision persistence and restart/recovery with real source evidence.

### Release
- Run the Windows x64 VST3/Standalone build and CoreTests.
- Verify the VST3 in FL Studio 20+ with actual host transport and MIDI routing.
- Verify the Standalone executable and package ZIP.
- Do not call the product complete until these gates are demonstrated by green CI and host smoke testing.


## Follow-up source status (2026-12-29)

The arrangement proposal serialization and approval-gated FI section mapping are implemented in source with regression coverage. This is not a completion claim: no Windows build or CoreTests result is recorded for this follow-up, and the deterministic composer still lacks practitioner-validated style/raga/tala datasets and real-host validation.


## Follow-up transfer and persistence hardening (2026-12-29)

Chamber import/export now use the same 400 MiB maximum file size as the shared project intake contract instead of the old 64 MiB cap. Music Vidya research completion/failure and BOSS-2/user preset review transitions now roll back in-memory state and sidecar writes when persistence fails. Regression tests cover the blocked-state-file rollback path and shared transfer limit. These changes remain unverified by a Windows build and CoreTests.


## Follow-up batch MIDI import (2026-12-30)

FI now imports all note-bearing tracks from a Standard MIDI file into separate composition slots in one transaction. It skips conductor/meta-only tracks, preserves track names, PPQ beat timing, note lengths, velocities and a single source MIDI channel per track, preflights the available 20-slot budget, and restores the complete FI slot/section/history state if any track fails. Mixed-channel tracks and SMPTE timing are rejected explicitly. Regression coverage verifies multi-track separation, source channel mapping and beat alignment. Windows CI for this change is pending.


### Mixed-channel MIDI import extension (2026-12-30)

Batch MIDI import now splits each note-bearing source track by its used MIDI channels. Every channel becomes a distinct FI composition slot with a channel-labelled track name, while note positions, durations and velocities remain tied to the original PPQ timeline. Capacity is calculated after splitting and the complete import remains rollback-safe. Regression coverage includes a single source track carrying two MIDI channels. This does not create more than 16 MIDI channels or 20 logical FI slots, and does not claim 20 independent host instrument destinations.
