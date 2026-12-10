# HOLD — Seven Office/FI work packages: implementation batch
Date: 2026-12-10
Base: `fi-chamber-migration` at `7294b8c27f9a5e800b8fd5c50e41efe8ae52b37a`
Branch: `hold/office-seven-implementation-20261210`
Status: **SOURCE PATCHES AND TESTS STAGED; NOT BUILT OR MERGED**

This branch is deliberately based on the real FI/Chamber implementation branch, not `main`. It is isolated from production and no GitHub Actions run was started.

## 1. ResearchEvidenceLedger SHA-256 compile failure
**Code changed**
- `Source/Office/Future/ResearchEvidenceLedger.cpp`: explicitly includes JUCE cryptography module header `juce_cryptography/juce_cryptography.h`.
- The existing CMake branch already links `juce::juce_cryptography` to both plug-in and test targets.

**Failure evidence**
- Windows Build run 323 (run ID `48423156171`) failed at `ResearchEvidenceLedger.cpp(24,43)` with MSVC C2039/C3861: `SHA256` is not a member/identifier in namespace `juce`.
- The compile log showed the failure occurred in the ledger translation unit; configure and earlier compilation steps succeeded.

**Regression test**
- `Tests/ResearchEvidenceLedgerTests.cpp`: added the SHA-256 known-answer test for UTF-8 bytes `abc` and expected digest `ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad`.

**Not yet verified:** no post-patch Windows build has been run.

## 2. FI schema, IDs and migration
**Code changed**
- `Source/FI/FITrackOffice.cpp`:
  - accepts only known schema versions 1 and 2; rejects unknown versions;
  - validates object/array shapes and exact 20-slot/40-pad counts;
  - validates stable slot identity and rejects duplicate/mismatched active IDs;
  - accepts the historical `-1` inactive-slot sentinel only for old schema-2 snapshots;
  - validates note bounds, pad layer/velocity/step-mask ranges, and external MIDI reference before committing;
  - persists slot index as the ID for every slot, including empty slots;
  - keeps schema-1 reserved-percussion-slot migration, shifting the legacy instrument slots into the composition bank.

**Regression tests**
- `Tests/FITrackOfficeTests.cpp`: adds schema-2 round-trip, 20 slot identity checks, all 40 pad layer round-trips, unknown schema rejection, duplicate ID rejection and unchanged-live-state assertions.

**Not yet verified:** Windows build/test execution is pending.

## 3. Active FI 20-slot UI and legacy 8-track retirement
The selected base already contains the active FI Workspace and 20-slot realtime engine:
- `Source/FI/FIWorkspaceComponent.cpp/.h` exposes 20 composition slots and the separate 40-pad bank.
- `Source/FI/FIRealtimeEngine.cpp/.h` uses 20 composition voices plus 40 separate percussion pads.
- `Source/Plugin/PluginProcessor.cpp` generates from FI realtime only.
- `Source/Plugin/PluginEditor.cpp` routes active Composition, MIDI Tools and FI Office pages to FI Workspace; the former 8-track arrangement controls are not the active composition page.
- `MultiTrackArrangement::trackCount == 8` remains as a legacy project reader for migration; it is not the active composition/MIDI output path.

No duplicate second 20-slot model has been added. The existing FI model remains the single active model.

## 4. BOSS-3 PDF extraction and audio ASR
**Existing integration verified by source inspection**
- `Boss3ResearchEngine` accepts an `EvidenceExtractionProvider` interface for PDF extraction and audio transcription.
- It routes `INGEST_PDF:` and `INGEST_AUDIO:` through that provider when one is configured, and records source evidence through `ResearchEvidenceLedger`.
- The fallback PDF parser is best-effort only; it does not decode compressed object streams, OCR scanned pages, encrypted documents or font-encoded glyph maps.
- Audio metadata reading is not ASR. Without a configured provider, the code explicitly reports that speech transcription did not occur.

**Test added**
- `Tests/Boss3EvidenceProviderTests.cpp`: creates a real PDF fixture and WAV audio fixture and verifies BOSS-3 dispatches both inputs to the configured provider and attaches returned text/transcript to the BOSS-2 review report.

**Outstanding release blocker:** this repository still has no concrete bundled/local PDF extraction + OCR provider and no concrete ASR engine/model/provider implementation. The new test uses a deterministic provider double to test the integration contract; it does not prove real-world OCR or speech recognition. Do not mark this work package complete until a real offline provider and supported language/model configuration are selected, implemented and tested against real PDF/audio fixtures.

## 5. Chamber Assistant folder and backup lifecycle
**Code changed**
- `Source/Plugin/PluginProcessor.cpp`: restores the Chamber Assistant custom root from settings after host state has populated `ConfigService`; writes the root path back into host state when saving plug-in state.
- Existing `PluginEditor.cpp` already provides the native folder picker, root path save, file import and file export controls.
- Existing `ChamberAssistantService.cpp` validates/creates the four managed areas (`BOSS1`, `BOSS2`, `BOSS3`, `Shared`), persists the root, rejects traversal, and refuses overwrites during import/export.

**Test added**
- `Tests/ChamberAssistantServiceTests.cpp`: tests managed folders, settings path restore after service reconstruction, real file import/export byte round-trip, overwrite rejection and traversal rejection.

**Not yet verified:** plug-in host-state save/restore and UI interaction require Windows/FL host testing.

## 6. BOSS-1 / BOSS-2 composition and MIDI application
**Existing implementation confirmed**
- `Boss1ComposerEngine` creates deterministic note data and a four-role arrangement proposal.
- `Boss2IntelligentCore` is the review authority.
- `FITrackOffice::applyApprovedArrangementReport` rejects non-approved tasks and validates the complete four-role note block before applying it.
- FI MIDI export writes selected/all approved tracks to Standard MIDI files.

**Test added**
- `Tests/OfficeCompositionEndToEndTests.cpp`: drives a real BOSS-2 task through BOSS-1 generation, verifies unapproved output cannot mutate FI, approves via BOSS-2, applies four role tracks and exports the approved arrangement; separately verifies a rejected proposal cannot mutate FI.

**Not yet verified:** test execution is pending.

## 7. Regression coverage
Added/extended:
- `Tests/ResearchEvidenceLedgerTests.cpp`: known-answer SHA-256.
- `Tests/FITrackOfficeTests.cpp`: schema/ID/migration, 20 slots, 40 pads, Piano Roll note edits, MIDI export and approval-gated application.
- `Tests/ChamberAssistantServiceTests.cpp`: path persistence and file transfer.
- `Tests/Boss3EvidenceProviderTests.cpp`: PDF/WAV ingestion provider handoff.
- `Tests/OfficeCompositionEndToEndTests.cpp`: BOSS-1/BOSS-2/FI approval and MIDI end-to-end path.

**Not yet verified:** no test suite, VST3 build, Standalone build, FL Studio smoke test or old-project fixture run has been executed on this branch.

## Release gates
- [ ] Re-run Windows x64 build; SHA-256 compile error is confirmed gone.
- [ ] Run `MBP_CoreTests` and retain full test output.
- [ ] Validate FI schema 1/2 fixtures and actual legacy FL project migration.
- [ ] Verify active UI/output uses 20 FI slots and separate 40 pads in FL Studio.
- [ ] Add and test a real offline PDF/OCR provider and a real offline ASR engine/model; test English/Hindi/Odia only where the selected engine supports them.
- [ ] Verify Chamber Assistant path persistence across host restart and import/export via UI.
- [ ] Verify BOSS-1/BOSS-2 integration and exported MIDI in FL Studio.
- [ ] Record commit SHA, toolchain, exact test commands and results.
- [ ] Do not merge until all gates pass.

## Actions policy
No Actions workflow has been started, re-run, or cancelled by this implementation batch. User retains control of the Actions buttons.
