# Chamber Assistant file operations

The Chamber Assistant owns one user-selected root directory and provisions four independent work areas:

- `BOSS1/` — Composer briefs, generated plans and track work records.
- `BOSS2/` — Intelligent Core decisions, task plans and approvals.
- `BOSS3/` — Research intake, source evidence and findings.
- `Shared/` — Material intentionally shared between Office members.

## Root selection and persistence

- On first launch, the Settings page prompts the user to choose a storage folder.
- The selected root is saved as `chamber.rootPath` in the plug-in state/configuration.
- On later launches or host-state restore, the saved root is restored if it still exists and is accessible. If it is missing, the default root remains active and the folder chooser is shown again.
- Root changes are routed through `OfficeRuntime` and `OfficeCoordinator`. BOSS-2's `office-events.jsonl` and `office-events.snapshot.json` follow the selected `BOSS2/` folder; BOSS-3's `research-evidence.jsonl` follows `BOSS3/`. When switching roots, journal lines are merged without duplicate lines, and the newest valid snapshot is retained. Existing source files are left in place as a recovery copy.

## Supported operations

| Operation | Behaviour |
|---|---|
| `LIST` | List the root directory. |
| `LIST:<relative-folder>` | List one folder, non-recursively. |
| `READ:<relative-file>` | Read a supported text file up to 1 MiB. |
| `CREATE_DIR:<relative-folder>` | Create a directory inside the configured root. |
| `WRITE:<relative-file>\n<contents>` | Create a new text file; existing files are never overwritten. |
| Settings: Choose folder | Select the Chamber root using the native folder picker. |
| Settings: Import file | Copy a selected file into `Shared/`; existing destinations are refused. |
| Settings: Export file | Export a file from inside the configured root; existing destinations are refused. |

Text writes are limited to TXT, Markdown, CSV, JSON, XML, YAML, LOG and INI. Absolute paths, dot segments and parent traversal are rejected. Listing is capped at 250 entries. Import/export is capped at 64 MiB per file. These operations are local; Chamber Assistant does not make network requests.

## BOSS-3 ingestion prerequisites

PDF text extraction, scanned-page OCR and audio transcription are provided by optional local tools. See `Documentation/BOSS3_OFFLINE_INGESTION.md`. Poppler, Tesseract traineddata, whisper.cpp and its model weights are not bundled. Their real-world Odia/Hindi/English accuracy must be validated on the target PC before being considered production-ready.

## Current boundaries

- The Chamber Assistant does not automatically index arbitrary documents or silently overwrite files.
- Whole-project backup/restore manifests, integrity verification and interrupted-restore recovery remain future acceptance work.
- BOSS-3's speech transcription is not music-audio analysis; pitch, onset, rhythm and performance analysis remain separate work.
- The native Settings UI, saved-root restore, import/export and evidence-ledger root migration are covered by source-level tests where possible; the final host interaction still requires Windows/FL Studio manual validation.

## Manual validation

1. Launch the plug-in and open Settings. On first launch, choose a writable storage folder.
2. Confirm `BOSS1`, `BOSS2`, `BOSS3` and `Shared` are present.
3. Dispatch LIST and LIST:BOSS1 through BOSS-2; confirm deterministic results.
4. Dispatch CREATE_DIR:BOSS1/briefs, then WRITE:BOSS1/briefs/smoke.md followed by a newline and sample text.
5. Dispatch READ:BOSS1/briefs/smoke.md and confirm the text matches.
6. Confirm a second WRITE to the same path is refused.
7. Confirm READ:../outside.txt and CREATE_DIR:../outside are rejected.
8. Change the Chamber root and verify BOSS-3 evidence history follows the new BOSS3 folder.
9. Restart the host/project and confirm the selected root is restored.
10. Verify file import/export and the complete Windows x64 VST3/Standalone package.
