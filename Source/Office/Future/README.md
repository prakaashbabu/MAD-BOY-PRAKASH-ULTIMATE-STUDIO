# MAD BOY PRAKASH – Office Runtime and Music Knowledge Integration

## BOSS communication path
BOSS-2 remains the sole dispatcher and reviewer. BOSS-3 research work is submitted as a correlated report to BOSS-2. After BOSS-2 approves it, a dependent BOSS-1 composition task is dispatched with the accepted research context. Reports return to BOSS-2 for review. This is an auditable BOSS-3 -> BOSS-2 -> BOSS-1 workflow, not an unmediated peer-to-peer bypass.

## Shared Music Vidya
The Hindi, Odia and Sambalpuri curriculum JSON files and manifest are embedded into the VST3/Standalone and test binaries through JUCE BinaryData. The runtime is offline-capable and passes the same read-only knowledge base to BOSS-1 and BOSS-3; BOSS-2 owns the dispatch policy and adds relevant knowledge context to work orders. Dataset claims remain bounded by the source and research-confidence notes in the JSON.

## BOSS-2 music rules
BOSS-2 owns Boss2MusicRuleEngine and exposes preset construction, melody evaluation and rule-catalog export. Composer work orders include the selected preset and rule catalog. Melody evaluation is an explicit API; it does not imply that the current composer scaffold has generated audio or MIDI.

## Runtime services
- `OfficeCoordinator` constructs the single `Boss3ResearchEngine` runtime under the configured Assistant workspace (`BOSS-3/`). That worker owns `Boss3Core`, the staging intake and bounded processing pool; `OfficeRuntime` delegates its BOSS-3 accessors to this same instance, so Office readiness checks and PRO VIDYA commands cannot drift onto separate cores or staging roots. A BOSS-3 startup failure is reported without silently claiming pipeline readiness; BOSS-2 persistence and host loading remain independently recoverable.
- The core catalog is metadata only until compatible local weights, reviewed licenses and an inference backend are installed. Runtime wiring does not claim that catalog entries are executable models.

- OfficeWorker accepts executable instructions only from BOSS-2 and returns correlated reports.
- OfficeCoordinator services BOSS-1, BOSS-3 and Chamber Assistant with a rotating first-seat order.
- OfficePersistenceStore maintains an append-only JSON-lines journal and validated snapshot.
- OfficeRuntime wires the decision observer, worker tick, report collection, snapshot save/restore and shared knowledge service.

## Boundaries
- BOSS-1 currently creates structured composition plans plus editable, rule-checked multitrack MIDI drafts from explicit key/scale/BPM/meter inputs and heuristic lyrics-to-MIDI drafts. These are deterministic drafts, not a trained generative-AI composer or a verified Odia/Sambalpuri performance model. BOSS-3 provides deterministic local audio/document/music-analysis tools and provenance-aware research workflows; it is not a generative-AI or automatic web-browsing service.
- Chamber Assistant is restricted to its configured workspace and rejects absolute/traversal paths. It supports bounded text preview, exclusive text-file creation, folder creation, per-area history, workspace backup/restore, and collision-safe auto-named text files and validated batch creation (up to 50 files per request, 1 MiB per file and 10 MiB total content). Batch requests validate every record before creating files and report partial completion if a filesystem write fails. It is not a general-purpose arbitrary-file editor.
- `EXTRACT_STAGED_DOCUMENT|<input-id>|<report.json>`, `OCR_STAGED_IMAGE|<input-id>|<report.json>|<language>`, and `TRANSCRIBE_STAGED_AUDIO|<input-id>|<whisper-model>|<report.json>` now enqueue one memory-heavy task each on the bounded BOSS-3 worker pool and return a job ID immediately. The worker reloads the staged manifest, reassembles and SHA-256-verifies the original, then invokes Poppler/Pandoc, Tesseract or whisper.cpp through argument-separated local process calls (120-second document/OCR timeout; 10-minute transcription timeout; 16 MiB extracted-text cap). The generated structured review report is the success artifact; `PROCESS_STATUS|<job-id>` exposes completion or the adapter error. Per-job checkpoints allow unfinished work to be resumed after restart using the same command and job identity. Output files are never overwritten. Tesseract language data and a compatible whisper.cpp model must already be installed locally; missing tools/models produce explicit job failures. These reports are navigation aids, not semantic understanding or automatic approval. `REVIEW_STAGED_TEXT|<input-id>|<report.json>` remains a bounded text-only review path.
- BOSS-3 processing uses a bounded shared CPU pool; each memory-heavy job is capped at half the configured worker count. Staged document extraction, OCR and transcription run as single-segment memory-heavy jobs. Audio pitch/rhythm, advanced harmony/motif/arrangement, regional descriptor and Indian-classical tonic/swara analysis can also be queued by supplying an output report path: `ANALYSE_AUDIO|audio-file|report.txt`, `ADVANCED_AUDIO_ANALYSIS|audio-file|report.txt`, `REGIONAL_MUSIC_ANALYSIS|audio-file|reviewed-profiles.json|report.txt`, or `INDIAN_CLASSICAL_ANALYSIS|audio-file|tonic-midi-hint|report.txt`. These are memory-heavy worker jobs with `PROCESS_STATUS|<job-id>` progress and per-job checkpoint resume; they refuse to overwrite an existing report. Audio analysis rejects missing/empty inputs and files larger than the 400 MB BOSS-3 intake limit before decoding; the bounded audio-window adapters also enforce that limit. Existing two-field synchronous commands remain supported for compatibility. `STAGE_INPUT|<absolute-file-path>` stages a supported file and returns its input ID. `REASSEMBLE_STAGED_INPUT|<input-id>` reconstructs the original file from overlapped segments and verifies the original source SHA-256. `VERIFY_STAGED_INPUT|<input-id>` schedules manifest-pinned SHA-256 verification for staged segments; `RESUME_STAGED_VERIFY|<input-id>` resumes that integrity job from its checkpoint after a restart, and `PROCESS_STATUS|<job-id>` reports progress. This verifies staging integrity; it is not a substitute for document extraction, audio transcription or AI inference.
- The journal is an audit trail; recovery uses the latest validated snapshot, not journal replay.
- Call OfficeRuntime::tick() and filesystem methods only from a controlled non-audio thread. Never use them in processBlock().


## Persistent BOSS-3 music knowledge memory
- The append-only `music-knowledge.jsonl` event log is guarded by a recursive JUCE critical section so fact writes, BOSS-2 approvals, snapshot imports/exports and searches cannot race within one service instance.
- Recovery reads are bounded to 64 MiB total, 100,000 valid events and 256 KiB per event row. Oversized or malformed rows are skipped with a visible storage warning; a log above 64 MiB blocks writes rather than silently truncating or replacing knowledge.
- Snapshot import/export retains append-only fact and approval events. A stored fact is still research-only until an explicit BOSS-2 approval event is present.
- These limits are defensive local-storage bounds, not a knowledge-quality or semantic-understanding guarantee.


### Approval trust boundary
BOSS-3 knowledge intake and snapshot import treat all fact-level approval flags as untrusted data. A fact is always stored as research-only; only a separate append-only approval event created through the explicit BOSS-2 approval command can promote it. Snapshot imports cannot forge approval by embedding `boss2Approved` or `approvedBy` in a fact row, and duplicate approvals from the same reviewer are rejected even if an imported task ID differs.


### Evidence-linked knowledge intake
- Knowledge facts can only be appended through `addFactFromEvidence` / `KNOWLEDGE_ADD_FROM_EVIDENCE|fact.json|evidence-report.json|claim-id`.
- The selected report claim must be marked acceptance-eligible, have a score >=0.85, no conflict, at least two independent sources, and matching evidence-ID arrays. The report file's SHA-256, claim ID, tier, and evidence IDs are stored on the fact event and survive snapshots.
- The legacy direct `KNOWLEDGE_ADD` command is intentionally blocked. Evidence eligibility is only a deterministic structural gate; it does not prove that the supplied source flags are truthful or cryptographically independent. BOSS-2 must still review the source material before approval.


BOSS-2 approval also rechecks that the target fact still carries the required evidence-report fingerprint, selected claim ID, eligible tier, and at least two independent evidence IDs. Snapshot import rejects facts without these provenance fields. Knowledge search exposes the report fingerprint and evidence IDs for human review.


The `KNOWLEDGE_APPROVE` command now requires the original evidence-report file as a sixth field. BOSS-2 approval recomputes its SHA-256 and rechecks the pinned claim, tier, score, conflict flag, and evidence-ID sets against the report. An imported fact with copied or fabricated provenance cannot be approved without the exact report bytes.
