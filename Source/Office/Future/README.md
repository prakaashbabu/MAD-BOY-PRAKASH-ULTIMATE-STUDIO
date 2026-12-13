# MAD BOY PRAKASH – Office Runtime and Music Knowledge Integration

## BOSS communication path
BOSS-2 remains the sole dispatcher and reviewer. BOSS-3 research work is submitted as a correlated report to BOSS-2. After BOSS-2 approves it, a dependent BOSS-1 composition task is dispatched with the accepted research context. Reports return to BOSS-2 for review. This is an auditable BOSS-3 -> BOSS-2 -> BOSS-1 workflow, not an unmediated peer-to-peer bypass.

## Shared Music Vidya
The Hindi, Odia and Sambalpuri curriculum JSON files and manifest are embedded into the VST3/Standalone and test binaries through JUCE BinaryData. The runtime is offline-capable and passes the same read-only knowledge base to BOSS-1 and BOSS-3; BOSS-2 owns the dispatch policy and adds relevant knowledge context to work orders. Dataset claims remain bounded by the source and research-confidence notes in the JSON.

## BOSS-2 music rules
BOSS-2 owns Boss2MusicRuleEngine and exposes preset construction, melody evaluation and rule-catalog export. Composer work orders include the selected preset and rule catalog. Melody evaluation is an explicit API; it does not imply that the current composer scaffold has generated audio or MIDI.

## Runtime services
- OfficeWorker accepts executable instructions only from BOSS-2 and returns correlated reports.
- OfficeCoordinator services BOSS-1, BOSS-3 and Chamber Assistant with a rotating first-seat order.
- OfficePersistenceStore maintains an append-only JSON-lines journal and validated snapshot.
- OfficeRuntime wires the decision observer, worker tick, report collection, snapshot save/restore and shared knowledge service.

## Boundaries
- BOSS-1 currently creates structured composition plans plus editable, rule-checked multitrack MIDI drafts from explicit key/scale/BPM/meter inputs and heuristic lyrics-to-MIDI drafts. These are deterministic drafts, not a trained generative-AI composer or a verified Odia/Sambalpuri performance model. BOSS-3 provides deterministic local audio/document/music-analysis tools and provenance-aware research workflows; it is not a generative-AI or automatic web-browsing service.
- Chamber Assistant is restricted to its configured workspace and rejects absolute/traversal paths. It supports bounded text preview, exclusive text-file creation, folder creation, per-area history, workspace backup/restore, and collision-safe auto-named text files and validated batch creation (up to 50 files per request, 1 MiB per file and 10 MiB total content). Batch requests validate every record before creating files and report partial completion if a filesystem write fails. It is not a general-purpose arbitrary-file editor.
- `EXTRACT_STAGED_DOCUMENT|<input-id>|<report.json>` accepts staged PDF and DOCX only, reloads the manifest, reassembles and SHA-256-verifies the original, invokes Poppler `pdftotext` or Pandoc through argument-separated local process calls (120-second timeout; 16 MiB extracted-text cap), then writes the bounded multilingual glossary/script-count evidence report. It refuses overwrites and reports missing tools instead of guessing. `REVIEW_STAGED_TEXT|<input-id>|<report.json>` remains the UTF-8 text-only route. Image OCR and audio transcription still require their separate explicit commands; neither is silently inferred. These reports are navigation aids, not semantic understanding or automatic approval.
- BOSS-3 processing uses a bounded shared CPU pool; each memory-heavy job is capped at half the configured worker count. `STAGE_INPUT|<absolute-file-path>` stages a supported file and returns its input ID. `REASSEMBLE_STAGED_INPUT|<input-id>` reconstructs the original file from overlapped segments and verifies the original source SHA-256. `VERIFY_STAGED_INPUT|<input-id>` schedules manifest-pinned SHA-256 verification for staged segments; `RESUME_STAGED_VERIFY|<input-id>` resumes that integrity job from its checkpoint after a restart, and `PROCESS_STATUS|<job-id>` reports progress. This verifies staging integrity; it is not a substitute for document extraction, audio transcription or AI inference.
- The journal is an audit trail; recovery uses the latest validated snapshot, not journal replay.
- Call OfficeRuntime::tick() and filesystem methods only from a controlled non-audio thread. Never use them in processBlock().
