> **SUPERSEDED:** This is the initial scope-only hold document based on `main`. The actual source-code implementation batch is on [`hold/office-seven-implementation-20261210`](https://github.com/prakaashbabu/MAD-BOY-PRAKASH-ULTIMATE-STUDIO/tree/hold/office-seven-implementation-20261210), based on `fi-chamber-migration`. Use that branch for the staged source changes and tests.

# HOLD — Office / FI seven-work-package implementation
Date: 2026-12-10
Status: **HOLD — specification and acceptance gates recorded; implementation and test execution not yet verified**
Branch: `hold/office-seven-workpackages-20261210`

## Scope lock
This hold package groups the seven requested workstreams into one coordinated implementation/review batch. Do not merge this branch or trigger GitHub Actions until the source changes and test matrix have been reviewed. Preserve the existing offline-first design and the approved FI model: 20 composition slots and 40 percussion pads. Do not reintroduce the retired 8-track model as the active composition model.

## Work package 1 — ResearchEvidenceLedger SHA-256 build failure
- Locate the exact compiler diagnostic and the declaration/definition/call sites for `ResearchEvidenceLedger`.
- Determine whether the failure is caused by an unavailable SHA-256 API, a missing include/link dependency, an incorrect type/signature, or a JUCE/platform compatibility mismatch.
- Correct the root cause in the smallest appropriate module; do not silence the diagnostic or replace hashing with a placeholder.
- Add/adjust a deterministic test using a known input and expected SHA-256 digest.
- Acceptance: Windows x64 Debug and Release compile; digest test passes; no weakened warning/error flags.

## Work package 2 — FI data safety and project migration
- Make the persisted FI schema version explicit and validate it before reading project data.
- Validate all 20 slot records and stable track IDs: IDs must be unique, non-empty, stable across save/load, and independent of display order.
- Reject or safely quarantine malformed/unsupported data without corrupting the source project.
- Implement versioned migration for older project schemas, including the legacy 8-track representation. Preserve compatible tracks and metadata; map missing slots deterministically; never silently discard unknown user data.
- Make migration atomic: write to a temporary destination, validate the migrated model, then replace/commit.
- Acceptance: fixtures for each supported legacy schema; round-trip save/load; duplicate/missing IDs; unknown future schema; interrupted migration; source file remains intact on failure.

## Work package 3 — Retire legacy 8-track UI; activate FI 20-slot model
- Trace all UI, state, serialization, MIDI routing, and tests still hard-coded to 8 tracks.
- Replace active composition UI/state bindings with the single FI 20-slot model.
- Keep 40 percussion pads as a separate 4x10 pad model; do not count pads as composition slots.
- Remove obsolete 8-track controls only after all references are migrated; retain legacy import/migration support.
- Acceptance: UI exposes 20 slots, all slots can be selected/edited/locked/muted/soloed as specified; no active 8-track arrays/constants remain outside migration compatibility code; MIDI routing addresses the intended stable slot IDs.

## Work package 4 — BOSS-3 real PDF extraction and audio ASR
- Implement real PDF text extraction (including multi-page documents, Unicode, metadata, empty/scanned PDFs and extraction errors). Detect scanned/image-only pages and report OCR as unsupported unless a real OCR engine is integrated.
- Implement real audio decoding and speech-to-text/ASR through an explicitly configured provider/engine. Support English, Hindi and Odia only where the selected engine actually supports them; report unsupported languages rather than fabricating transcripts.
- Preserve source provenance: file/page or audio time ranges, extraction engine, language, confidence where available, and errors.
- Keep processing offline-first; online processing must be explicitly enabled by the user and never start automatically.
- Acceptance: real sample PDF and audio fixtures; Unicode and multilingual tests; corrupt/empty files; no-network offline test; opt-in online test with provider failure handling; transcript provenance checks.

## Work package 5 — Chamber Assistant storage and backup
- Add a native Settings folder picker; validate chosen path for existence, readability and writability.
- On first launch, request a folder; persist the selected path in settings and reuse it on later launches. If the folder disappears or becomes inaccessible, show a recovery prompt and do not silently redirect user data.
- Keep separate managed areas for BOSS-1, BOSS-2, BOSS-3 and shared data.
- Implement import/export for configuration, knowledge/settings backup and learned data with a versioned manifest. Treat paths as portable references and resolve conflicts safely; never overwrite user files without an explicit policy/confirmation.
- Acceptance: first launch, restart persistence, missing folder, permission denied, path containing Unicode/spaces, export/import round-trip, corrupt archive, duplicate names, partial failure rollback.

## Work package 6 — BOSS-1/BOSS-2 composition, approval and MIDI integration
- Verify BOSS-2 is the single authority for incoming requests, planning, assignments, approval state and orchestration.
- Verify BOSS-1 receives a concrete plan, generates actual composition/note data, reports results and applies only approved results.
- Define explicit states and transitions: requested → planned → generated → reviewed → approved/rejected → applied. Prevent rejected/unreviewed work from reaching MIDI output.
- Validate generated MIDI events, tempo, time signature, channel/track mapping and stable FI slot IDs. Ensure live audition routes to user-selected FL instruments; do not auto-insert instruments or silently write to the FL Piano Roll.
- Acceptance: end-to-end deterministic composition test; approval gate tests; rejection/no-op tests; MIDI event inspection; cancellation/error/retry; BOSS-2 audit/report trail.

## Work package 7 — Full regression matrix
- 40 percussion pads: 4x10 layout, layer assignment, lock, mute/on-off, play/solo, selection and persistence.
- FI 20 composition slots: create/edit/reorder/lock/mute/solo/multiselect/regenerate and stable-ID persistence.
- Piano Roll: editing, note boundaries, undo/redo and synchronization behavior where enabled.
- Project save/load: current schema, legacy migration, repeated round-trips, corrupt/partial files and recovery.
- Integration: BOSS-1/BOSS-2 approval-to-MIDI path; BOSS-3 evidence ingestion; Chamber Assistant backup/restore.
- Acceptance: automated unit/integration tests plus a manual FL Studio 20+ Windows x64 smoke test. Record exact commit, compiler, OS, test command and pass/fail evidence.

## Required implementation order (single coordinated batch)
1. Reproduce and fix the SHA-256 compile failure.
2. Establish schema/ID invariants and migration fixtures.
3. Cut the active UI/state/MIDI path over to FI 20 slots while preserving legacy import.
4. Complete BOSS-3 extraction/ASR with explicit capability and offline/online boundaries.
5. Complete Chamber Assistant storage and backup lifecycle.
6. Complete BOSS-1/BOSS-2 approval and MIDI integration.
7. Run the full regression matrix and document evidence.

## Release gate — all must be true
- [ ] No compile errors in supported Windows x64 configurations.
- [ ] SHA-256 known-answer test passes.
- [ ] FI schema validation and every supported legacy migration fixture pass.
- [ ] Active composition UI/state/MIDI model is 20 slots; 40 pads remain separate.
- [ ] PDF extraction and audio ASR operate on real files and preserve provenance.
- [ ] Chamber Assistant folder selection, persistence and backup round-trip pass.
- [ ] BOSS-1/BOSS-2 composition approval and MIDI application integration tests pass.
- [ ] Full regression matrix passes, including FL Studio smoke test.
- [ ] No Actions run is started until the user explicitly asks to run it.

## Evidence and honesty requirements
For each work package, record changed paths, commit SHA, tests run, test output and any remaining limitation. Do not mark a task complete based on a plan, stub, mock, compile-only check or a test that does not exercise real file/audio/MIDI behavior. Do not claim the SHA-256 defect is fixed until the original failing build reproduces cleanly after the patch.

## Current repository inspection note
The linked repository identified for this task is `prakaashbabu/MAD-BOY-PRAKASH-ULTIMATE-STUDIO` (default branch `main`). Its GitHub code-search index is currently unavailable, and the initial repository README is only a short foundation note. Therefore this hold document records the full scope and objective acceptance gates; it is not evidence that the seven implementations or tests have already been completed.
