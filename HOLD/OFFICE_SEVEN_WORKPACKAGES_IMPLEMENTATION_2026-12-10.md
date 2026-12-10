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
- `Source/Plugin/PluginEditor.cpp` now has the dormant legacy 8-track arrangement widgets, step-generator widgets, unreachable layout branches and their callbacks removed. Composition, MIDI Tools and FI Office remain routed to the single FI Workspace.
- The old `MultiTrackArrangement::trackCount == 8` model remains in processor/state migration code only so old projects can be read; it is no longer represented by an editor UI.

**Not yet verified:** compile and FL Studio UI smoke test are pending.

## 4. BOSS-3 PDF extraction and audio ASR
**New implementation staged**
- Added `OfflineEvidenceExtractionProvider` and wired it into `OfficeCoordinator`; BOSS-3 now receives a real local provider by default rather than requiring an external caller to inject one.
- Text PDFs use Poppler `pdftotext`; scanned PDFs can fall back to Poppler `pdftoppm` plus Tesseract OCR (bounded to 40 pages).
- Audio uses a local `whisper-cli` executable and a user-installed multilingual whisper.cpp model; language auto-detection is requested.
- Added `Documentation/BOSS3_OFFLINE_INGESTION.md` with executable/model setup and language-pack configuration, plus provider rejection-path tests.
- No network access is used by this provider; subprocess output is drained while running and temporary OCR/transcript files are removed.

**Important deployment boundary:** Poppler, Tesseract traineddata and whisper.cpp/model weights are external local prerequisites and are not bundled in this repository. Configure `MBP_PDFTOTEXT`, `MBP_PDFTOPPM`, `MBP_TESSERACT`, `MBP_TESSERACT_LANG`, `MBP_WHISPER_CLI` and `MBP_WHISPER_MODEL` as documented. Until these tools/models are installed and tested with real Odia/Hindi/English material, real-world extraction/ASR must not be marked verified.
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
- `Source/FI/FIWorkspaceComponent.cpp/.h`: adds per-pad selection, lock/unlock, layer, velocity and 16-step mask editing for all 40 pads.
- `Source/FI/FIWorkspaceComponent.cpp/.h`: adds a BOSS-2 dashboard for creating work orders, selecting and inspecting reports, approve/revise/retry/cancel/status-request actions, and applying approved arrangement reports into FI.
- `Source/Office/Future/OfficeRuntime.cpp`: records BOSS-2 approval/revision/failure/cancellation decisions against BOSS-3 evidence ledger records by the explicit evidence ID in the correlated task report; corrupt/invalid snapshots are now rejected and reported rather than silently treated as first launch.

**Not yet verified:** test execution is pending.

## 7. Regression coverage
Added/extended:
- `Tests/ResearchEvidenceLedgerTests.cpp`: known-answer SHA-256.
- `Tests/FITrackOfficeTests.cpp`: schema/ID/migration, 20 slots, 40 pad properties, Piano Roll note edits, MIDI export and approval-gated application.
- `Tests/ChamberAssistantServiceTests.cpp`: path persistence and file transfer.
- `Tests/Boss3EvidenceProviderTests.cpp`: PDF/WAV ingestion provider handoff and BOSS-2 evidence-ledger review decisions.
- `Tests/OfflineEvidenceExtractionProviderTests.cpp`: invalid PDF/audio rejection paths.
- `Tests/FITrackOfficeTests.cpp`: all 40 pad properties (enabled, locked, layer, velocity, step mask) round-trip.
- `Tests/OfficeCompositionEndToEndTests.cpp`: BOSS-1/BOSS-2/FI approval and MIDI end-to-end path.
- `Tests/OfficeRuntimeTests.cpp`: corrupt Office snapshot is rejected and reported.
- `Tests/Boss3EvidenceProviderTests.cpp`: verifies evidence ledger status after BOSS-2 approval and revision request.

**Not yet verified:** no test suite, VST3 build, Standalone build, FL Studio smoke test or old-project fixture run has been executed on this branch.

## Release gates
- [ ] Re-run Windows x64 build; SHA-256 compile error is confirmed gone.
- [ ] Run `MBP_CoreTests` and retain full test output.
- [ ] Validate FI schema 1/2 fixtures and actual legacy FL project migration.
- [ ] Verify active UI/output uses 20 FI slots and separate 40 pads in FL Studio.
- [ ] Install Poppler, Tesseract `eng`/`hin`/`ori` traineddata and whisper.cpp multilingual model on the target Windows PC; test real PDFs and real speech recordings in English/Hindi/Odia.
- [ ] Verify Chamber Assistant path persistence across host restart and import/export via UI; implement whole-project backup/restore manifest and interrupted-restore recovery.
- [ ] Verify BOSS-1/BOSS-2 dashboard actions and exported MIDI in FL Studio.
- [ ] Record commit SHA, toolchain, exact test commands and results.
- [ ] Do not merge until all gates pass.

## A–Z audit: additional product-level release blockers
These are outside the original seven work packages and are not being hidden as “complete”:
- BOSS-1 is currently a deterministic offline seed/role composer. Production multi-style composition with professionally validated Odia/Sambalpuri folk grammar, Indian classical raga/tala constraints and section-level phrase development remains to be implemented and reviewed.
- FI's eight section selectors currently switch realtime step-pattern masks; section-specific Piano Roll note banks and arrangement editing are not yet complete.
- External MIDI reference files are validated and stored, but reference-note extraction, beat/key analysis and automatic alignment to FI tracks remain outstanding.
- BOSS-3 speech ASR does not equal music-audio analysis. Pitch, rhythm, onset, tempo and performance analysis for recorded music remains outstanding.
- Chamber Assistant still needs whole-project backup/restore with integrity manifests, interrupted-restore recovery and a missing-root recovery test.
- Overview, Rhythm, Instruments, Library and parts of Settings still contain preview/scaffolding controls documented in `Documentation/ARCHITECTURE.md`; they must be connected to approved engines or clearly removed/disabled before a full product-completion claim.
- Automatic Patcher graph/module/cable editing remains behind a host-supported integration proof gate. The VST3 alone has no standard API for editing FL Studio's Patcher graph; retain the guided Patcher Setup Assistant until a supported bridge is demonstrated.
- Final release still requires Windows x64 compile/test, package artifact inspection and manual FL Studio 20+ host validation. These cannot be honestly certified from source uploads alone.

## Actions policy
No Actions workflow has been started, re-run, or cancelled by this implementation batch. User retains control of the Actions buttons.
