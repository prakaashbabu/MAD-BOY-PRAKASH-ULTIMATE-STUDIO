# PRO VIDYA — Universal Input Pipeline
## Core initialization fail-closed behavior
- `Boss3ResearchEngine` records the result and error from `Boss3Core::initialise()`.
- If core initialization fails (for example, invalid/corrupt model-registry persistence), all BOSS-3 operational commands are rejected with an explicit failure report; only `BOSS3_STATUS` remains available for diagnosis.
- The status envelope reports `success=false` on initialization failure. This prevents a partially initialized core from appearing ready or accepting model/processing work.

## First implementation slice
Boss3InputManager is the BOSS-3-only intake boundary. It accepts audio, MIDI, PDF, common document formats, images and text. It rejects empty, unsupported and over-limit files before staging.
- Maximum source size: 400 MiB (400 × 1024 × 1024 bytes).
- Segment window: 8 MiB.
- Overlap: 1 MiB between adjacent segments.
- Read/write buffer: 256 KiB.
- SHA-256 is calculated using the file-based JUCE API; no whole-file MemoryBlock is allocated by this class.
- Each input receives an isolated directory and JSON manifest containing source identity, size, hash, segment offsets and sizes.
- Failed staging removes the incomplete input directory.

The manager performs intake and segmentation only. It does not claim PDF extraction, OCR, transcription, MIDI interpretation or musical understanding. Those processors consume staged segments in later phases.

## Integration boundary
Call stage() from a controlled non-audio thread. Never call it from AudioProcessor::processBlock(), a real-time MIDI callback or a UI paint callback. The original source is not modified.

## Next integration work
1. Wire the manager into BOSS-3 command dispatch without blocking the audio thread.
2. Replace legacy 64 MB evidence and learning limits with streaming fingerprints and staged references.
3. Add resumable segment manifests and bounded worker scheduling.
4. Add format-specific extraction adapters and evidence-ledger linkage.


## Core foundation added in the next implementation batch

BOSS-3 now owns a core configuration, a hardware probe, a bounded CPU worker scheduler and a persistent model catalog. The initial catalog lists MERT, MT3, Demucs, BS-RoFormer and MOSS-Music as catalog entries only; no weights are bundled, downloaded or silently enabled. A model can only be marked locally available after a weights file exists and a matching license identifier is supplied.

The hardware probe currently reports logical CPU capacity. GPU is deliberately reported as unavailable until a supported runtime/backend is actually integrated; selecting GPU safely falls back to CPU. Memory-heavy tasks are limited to at most half the configured worker budget. BOSS3_STATUS returns the local core configuration and detected capabilities.

This is architecture and scheduling groundwork, not a claim that any listed model is installed or that GPU inference is working.


## High-speed processing foundation

BOSS-3 now has a bounded worker-pool engine. Work is represented as independent segments and submitted with a stable job ID, a checkpoint path and a segment callback. Completed segment indexes are persisted in a versioned JSON checkpoint after each completion. A later resume call validates the job ID and segment count and schedules only unfinished segments. A failed segment is recorded and prevents remaining queued segments for that job from starting; already completed segments remain checkpointed. The BOSS-3 command interface exposes PROCESS_STATUS|job-id for job progress reporting.

The engine uses the BOSS-3 speed controller's CPU worker budget. It is a processing foundation: concrete audio/PDF/MIDI adapters still need to submit their segment processors. No performance benchmark or runtime verification has been run.

## Fundamental audio intelligence foundation

The current local audio analyzer reports RMS/peak, autocorrelation pitch estimate, spectral peak candidates and an envelope-autocorrelation tempo estimate. Chroma/key/onset/timbre descriptor wiring and validated beat tracking remain pending. Tempo and pitch values are estimates, not verified musical labels. Audio file analysis still reads a bounded first-minute window.


## Advanced music intelligence foundation

BOSS-3 now exposes ADVANCED_AUDIO_ANALYSIS|path and AUDIO_TO_MIDI|source|destination. The first reports heuristic chord candidates, repeated four-note interval fingerprints and coarse energy/chroma arrangement regions. The second exports a bounded polyphonic spectral-peak MIDI draft (up to five simultaneous candidates by default) from a maximum 60-second decoded window. These are analysis aids, not a trained transcription model: note boundaries, harmonics, chords, tempo alignment and arrangement labels need human review. A local source-separation adapter can launch an explicitly supplied executable with caller-supplied arguments and verifies expected stem files; it does not download, bundle or claim to provide Demucs/BS-RoFormer weights.


## Indian classical intelligence foundation

BOSS-3 accepts INDIAN_CLASSICAL_ANALYSIS|audio-file|tonic-midi (tonic-midi optional; omit or use -1 for a pitch-class estimate). It reports a tonic candidate and relative swara sequence. The API accepts caller-supplied reviewed raga profiles (allowed swaras) and tala profiles (matra accent weights and optional bol labels). No built-in raga/tala catalogue is asserted as authoritative, and the command intentionally supplies no profiles by default. Therefore it does not invent named raga/tala/bol results. Current pitch and pulse extraction are heuristic and require musical validation.


## Odia/Sambalpuri regional intelligence foundation

Commands: REGIONAL_MUSIC_ANALYSIS|audio-file|optional-profile-json and REGIONAL_TEXT_REVIEW|text-file. Regional JSON must contain a profiles array. Each eligible profile requires an ID, tradition, style, reviewStatus=reviewed, source title, creator and source location. Optional tags cover language, form, instruments and reference terms; optional numeric descriptors cover tempo, spectral centroid and onset-rate proxies. Unreviewed or incomplete profiles are rejected. Audio analysis reports generic descriptors and only compares with eligible profiles; an empty profile set produces no regional style label. Text review counts Unicode script ranges only and does not infer language, dialect, authorship or tradition. No built-in folk corpus is asserted as verified.


## Document and music-theory evidence review

Command: `DOCUMENT_MUSIC_THEORY_REVIEW|extracted-text-file|report-json`. Supply UTF-8 text produced by the existing PDF/DOCUMENT extraction commands. The reviewer fingerprints the extracted source, splits form-feed-delimited pages when available (otherwise treats the text as page 1), counts broad Latin/Devanagari/Odia Unicode ranges, and indexes an explicit glossary of music-theory terms in English, Hindi and Odia. Each match carries the source filename, page number and matched term in JSON.

This is a source-navigation and evidence-indexing foundation, not an AI tutor or a claim that a term's meaning has been understood. Script counts do not prove document language. Page numbers are reliable only when the upstream extractor preserves page form-feeds; otherwise the report records that page boundaries were unavailable. Translation, OCR, notation recognition, semantic explanations and authoritative theory validation remain separate tasks.


## AI model intelligence manager

- `MODEL_MANAGER_STATUS` reports the registered catalog, local state, offline policy and hardware/runtime limits.
- `MODEL_PACKAGE_INSPECT|manifest.json` inspects a local package manifest and validates the relative weights path, exact byte size and SHA-256 before reporting package metadata. It does not load or execute the model.
- The C++ activation API requires a license identifier explicitly supplied in BOSS-2's reviewed allow-list. A model package cannot self-approve its license.
- Runtime compatibility, GPU fallback and memory fit are reported conservatively. GPU execution, model inference adapters, network downloads and quantization remain unavailable until separately implemented and explicitly enabled.
- Model package manifest schema version 1 fields: `modelId`, `family`, `version`, `purpose`, `architecture`, `runtime`, `minimumRuntimeVersion`, `precision`, `licenseId`, `licenseUrl`, `weightsPath` (relative path), `weightsBytes`, `weightsSha256`, `requiredMemoryMegabytes`, `gpuCapable`, and optional `supportedQuantization`.


## Evidence and confidence validation

Command: `EVIDENCE_VALIDATE|claims.json|validation-report.json`. Schema version 1 expects a `claims` array. Each claim has `claimId`, `taskType`, `claim` and an `evidence` array. Each evidence item provides `evidenceId`, `sourceType`, `method`, numeric `confidence` from 0 to 1, `sourceIntegrityVerified`, `independentlyCorroborated`, and optional `candidateLabel`.

Only integrity-verified, structurally complete evidence contributes to the score. Acceptance eligibility requires score >=0.85, at least two independently corroborated evidence items and no candidate-label conflict. Scores 0.70–0.849 are provisional; below 0.70 is uncertain. Conflicting labels reduce the score and prevent acceptance eligibility. This deterministic score is not a calibrated probability, does not independently verify the supplied integrity flag, and never auto-approves: eligible claims go to BOSS-2 for human/office review.


## Music knowledge memory

BOSS-3 stores knowledge events under its local `Knowledge/music-knowledge.jsonl` directory. Commands: `KNOWLEDGE_ADD|fact.json`, `KNOWLEDGE_SEARCH|topic`, `KNOWLEDGE_STATUS`, `KNOWLEDGE_EXPORT|snapshot.json`, and `KNOWLEDGE_IMPORT|snapshot.json`. Fact JSON includes `topic`, `content`, `sourceHash` (64-character SHA-256), `sourceRef`, `method`, and `evidenceScore` (0..1). Optional approval fields are `boss2Approved` and `approvedBy`; an approval flag without an approver is rejected. Unapproved facts are always displayed as research-only.

Events are append-only and replayed on startup, with per-topic version numbers and fact-ID deduplication during snapshot import. Identical topic/content/source fingerprints are rejected as duplicate additions. Export preserves the event history; import merges new fact IDs without overwriting existing events. Source fingerprinting uses JUCE's file-based SHA-256 path. This first memory slice is a local event store and topic index, not yet a semantic/vector knowledge graph; automatic cross-domain relation inference and a BOSS-2 approval transport are Phase 12 work.


## BOSS-2 reporting, review and approved knowledge

Every completed BOSS-3 command returns a schema-v1 JSON envelope containing component, operation, success, correlation ID, timestamp, report text, reviewRequired=true and automaticApproval=false. The existing OfficeWorker message bus sends that report to BOSS-2 against the task correlation ID. BOSS-2 records the report schema/component and leaves the task in AwaitingReview.

BOSS-2 may approve a completed BOSS-3 research task. Only after approval, it may create a BOSS-1 task with the approved research report embedded in instructions and the research task as a prerequisite. BOSS-2 may also dispatch KNOWLEDGE_APPROVE|fact-id|reviewer-id|review-note to BOSS-3 after approving the source research task. BOSS-3 appends a separate approval event; a fact becomes BOSS-2-approved only when that event exists. Worker commands remain accepted only from the BOSS-2 seat. Rejection/revision uses the existing BOSS-2 task review workflow.

The report envelope does not imply calibrated confidence or verified domain truth. BOSS-2 must inspect evidence and limitations before approving. Composer routing rejects unapproved research and preserves the source task ID as a prerequisite/audit link.


## Source-level integration audit follow-up

The BOSS-2 snapshot now persists and restores the structured BOSS-3 report metadata (schema version, component identity, success and mandatory-review flags). Approval rejects a BOSS-3 task if this metadata is missing, malformed, unsuccessful, or not marked for review. This prevents a restored or legacy/plain-text report from being approved as a structured PRO VIDYA result. The associated runtime test source checks metadata before and after snapshot restoration; it has not been executed.


## BOSS-2 decision rationale gate

BOSS-2 now requires a non-empty review rationale for every approval as well as every revision request. Approval notes are trimmed and persisted as the decision event note; the previous implicit generic approval fallback has been removed. The office actor remains BOSS-2, while the rationale supplies the audit explanation. A separate authenticated human reviewer identity is not yet represented in the current Office identity model.


## Evidence validator duplicate-source hardening

The validator now deduplicates evidence by evidenceId before scoring. Repeated copies of one ledger ID cannot inflate validEvidenceCount or independentSourceCount. Each claim's JSON result also carries the distinct integrity-flagged evidence IDs and the subset marked independently corroborated, allowing a later BOSS-2 gate to cross-check them against the authoritative evidence ledger. These arrays are provenance pointers, not proof: the input integrity/independence flags remain untrusted until BOSS-2 verifies source hashes and reviews source independence. No automatic approval is enabled.


## BOSS-2 validator-report evidence gate

BOSS-2 now exposes a validator-report review path for schema-v1 reports. It requires a unique selected claim with the acceptance-eligible tier, score >=0.85, no conflict, and at least two valid and independently listed evidence IDs. It ignores the report's integrity flags as authority: every referenced source must be re-hashed against the local evidence ledger. The independently listed sources must have distinct captured SHA-256 hashes. Only after all checks pass are the evidence review events appended and the research task approved. This is a conservative distinct-content check; distinct hashes do not prove independent authorship or truth, which still requires BOSS-2's documented human review rationale.

The single-evidence approval path now finalizes through the same private reviewed-task transition rather than calling the public generic approval gate that intentionally blocks BOSS-3 approvals when a ledger is configured. This resolves a source-level self-blocking path identified during the audit.


The BOSS-2 report gate also requires the report's valid-evidence and independent-source counts to exactly match the corresponding unique ID arrays. This rejects internally inconsistent summaries rather than accepting inflated count fields.


## Knowledge approval provenance link

BOSS-2 knowledge-promotion commands now carry the originating approved PRO VIDYA research task ID. BOSS-3 requires this fifth command field before it appends a knowledge approval event. The append-only event stores the originating task ID, approver identifier and review rationale; replay and export/import preserve the fields because the event itself is persisted. This creates an auditable task-to-fact approval link. The approver identifier remains a supplied BOSS-2 workflow identity, not cryptographic user authentication.


### Knowledge approval provenance hardening (Audit Batch 6)
- Approval replay ignores malformed approval events missing approver, rationale, or originating research task ID.
- Snapshot import rejects orphan approval events that do not reference a fact already present in the local log or earlier in the imported event stream. Imported approval rows must include all provenance fields.
- Duplicate approval by the same reviewer for the same fact is rejected; import idempotency keys include the originating task ID.
- These checks preserve traceability but do not authenticate the reviewer or independently prove that a supplied task ID was approved by BOSS-2; that remains a separate trust-boundary requirement.


### BOSS-2 original-claim recomputation (Audit Batch 7)
- The BOSS-2 evidence review path now accepts original schema-v1 claim input and recomputes tier, score, conflicts and evidence counts internally using the shared deterministic evaluator. Precomputed tier/count/conflict/aggregate score fields are no longer used.
- BOSS-2 ignores caller-supplied source-integrity flags and re-hashes every referenced source against its local Evidence Ledger. It additionally requires distinct authoritative hashes for items declared independently corroborated.
- Per-evidence confidence values and independence declarations remain supplied claims, not cryptographically authenticated attestations. Distinct hashes do not prove independent authorship. Authenticated evidence/reviewer identity remains future work.


### BOSS-2 approval precondition ordering (Audit Batch 8)
- Both single-evidence and multi-evidence approval paths now verify the structured successful BOSS-3 report envelope before writing Accepted review events to the Evidence Ledger. This prevents a known partial-state case where evidence could be marked Accepted even though the research task could never pass the report-envelope approval gate.
- The task's current AwaitingReview state and report identity/success/review-required metadata are checked before evidence ledger mutation. This is a source-level guard; concurrent mutation and durable multi-record transaction guarantees are not yet provided.


### Evidence Ledger review-batch consistency (Audit Batch 9)
- Added a single append-only `evidence-review-batch` event for multi-evidence decisions. BOSS-2 now validates all evidence IDs first, writes one batch event, and checks that every ID resolves to Accepted afterward; it no longer appends one Accepted event per source.
- The ledger's latest-review lookup understands both legacy single-review events and new batch events, preserving old JSONL history.
- Invalid or duplicate IDs reject the entire batch before writing. The batch event carries a transaction ID for audit correlation.
- This reduces partial multi-line state, but it is not a filesystem/database ACID guarantee: a power loss during the single append can still leave a truncated final JSONL line, and task-state plus ledger-state are not one cross-resource transaction. No runtime tests/builds were run.


### Evidence Ledger corruption detection and fail-closed recovery boundary (Audit Batch 10)
- Added `hasCorruptRecords()`, which checks every non-empty JSONL line and flags malformed JSON or non-object records.
- Source capture and review-batch append now refuse to write when the ledger is damaged. Source-integrity verification and latest-review lookup also fail closed, preventing silently skipped corrupt lines from being treated as a complete audit history.
- The ledger is deliberately not auto-truncated or auto-repaired: recovery must preserve the damaged file for inspection rather than guessing which bytes/events are safe to discard.
- Added test source covering a truncated JSONL tail and verifying that reads requiring trusted history and all writes are blocked. Tests were not executed.


### Complete-history read guard (Audit Batch 11)
- `loadRecords()` now returns no records whenever any JSONL line is malformed. Previously it skipped bad lines and could expose the valid prefix as if it were a complete history to a future caller that forgot to check the corruption flag.
- Added a test-source case with one valid record followed by a damaged tail; the expected behavior is an empty result, not a partial ledger.
- This is a fail-closed read policy, not automatic repair. The original file remains untouched for manual recovery. No build or test execution was performed.


### Read-only Evidence Ledger integrity diagnostics (Audit Batch 12)
- Added `inspectIntegrity()`, a read-only report with readable/corrupt state, count of valid records before the first failure, one-based malformed line number, and a bounded 160-character preview.
- `hasCorruptRecords()` now delegates to the same inspection logic, keeping the fail-closed policy consistent.
- Added test-source assertions for a valid first line followed by a malformed second line, including the diagnostic location and proof the source file remains unchanged.
- Diagnostics do not repair, truncate, export, or overwrite the original ledger. Any recovery copy must be a separately reviewed operation. No builds or tests were executed.


### BOSS-2 durable task-transition journal (Audit Batch 13)
- The Office decision observer now appends a single `office-task-transition` JSONL event containing both the decision and the resulting full task state. This makes the approval/revision/status transition replayable even if a crash occurs before the next snapshot.
- Startup merges transitions newer than the snapshot's latest decision sequence into the restored task/decision arrays, then runs the existing snapshot validation and outstanding-task recovery.
- Added test source simulating an approval followed by restart without calling `saveOfficeSnapshot()`; the restored task is expected to remain Approved with its review rationale.
- This is append-journal recovery, not a multi-file ACID transaction. A truncated/corrupt office journal still needs its own fail-closed integrity policy; no build or tests were executed.


### Office decision journal corruption guard (Audit Batch 14)
- Added `OfficePersistenceStore::hasCorruptEvents()` to detect malformed or non-object JSONL records.
- `loadEvents()` now returns no records if any non-empty journal line is corrupt; it never exposes a partial event history.
- `OfficeRuntime::restoreOfficeSnapshot()` now fails startup restoration when the Office journal is corrupt, rather than silently restoring a potentially stale snapshot and losing a decision.
- Added test-source coverage for a valid journal prefix followed by a damaged tail, empty replay, startup-restore failure, and preservation of the original journal bytes.
- This is intentionally fail-closed; it does not auto-repair or truncate. No build or tests were executed.


- Follow-up hardening: `appendEvent()` and `saveSnapshot()` also refuse writes while the journal is corrupt, preventing new decisions or snapshots from being appended over an unresolved damaged history.


### Authenticated BOSS-2 reviewer identity gate (Audit Batch 15)
- BOSS-2 approvals fail closed unless the trusted host reviewer identity provider supplies a bounded authenticated principal. This is an integration interface, not a built-in sign-in system; production must wire it to the host session provider.

### Human-reviewed evidence provenance gate (Audit Batch 16)
- BOSS-2 records human-reviewed source-origin groups in the Evidence Ledger. Approval ignores caller-supplied independence flags and requires distinct reviewed groups and distinct hashes. This remains a human provenance assertion, not cryptographic proof of authorship.

### Cross-store approval correlation (Audit Batch 17)
- BOSS-2 evidence review batches carry a transaction UUID, originating task ID and authenticated reviewer ID; the corresponding Office evidence-review decision stores the same UUID.
- This is a forensic correlation link, not a cross-store atomic transaction.

### BOSS-2 approval recovery inspection (Audit Batch 18)
- `inspectEvidenceApprovalRecovery()` is read-only and reports evidence review transactions that do not line up with the BOSS-2 decision/task state.
- It does not repair or mutate either journal.

### Authenticated recovery disposition record (Audit Batch 19)
- The authenticated disposition is an audit decision only; it never mutates evidence/task status.

### Recovery application preflight (Audit Batch 20)
- Preflight is read-only and reports all blockers; it never mutates either journal.

### Durable recovery application intent (Audit Batch 21)
- Phase 1 records an authenticated, explicit durable intent but performs no status mutation.

### Prepared recovery readiness inspection (Audit Batch 22)
- The readiness inspector remains read-only and never applies a recovery.

### Deterministic recovery application plan (Audit Batch 23)
- `buildEvidenceRecoveryApplicationPlan(taskId, transactionId)` produces a read-only plan only after the prepared-intent readiness gate passes.
- It carries the exact evidence ID array, target evidence review status (`Accepted` or `Rejected`), and intended BOSS-2 task transition (`approve-boss3-research-task` or `request-boss3-revision`).
- It requires the task still be `AwaitingReview`; any other state blocks the plan rather than guessing whether a previous partial application occurred.
- The result always states `actionPerformed=false`, `canApply=false`, and `requiresSeparateApplyAuthorization=true`. It is an auditable execution plan, not the apply operation. Actual mutation remains disabled until an idempotent cross-journal recovery protocol can be guaranteed. No builds or tests were run.
- `inspectPreparedEvidenceRecoveryApplication(taskId, transactionId)` is the read-only Phase 2 gate.
- It rechecks Evidence Ledger/task/source integrity preconditions while allowing the already-prepared intent, then verifies exactly one durable prepared record, matching disposition, matching authenticated reviewer and non-empty confirmation.
- It returns `readyForExplicitApply` only when every blocker is clear. It always reports `readOnly=true`, `actionPerformed=false`, and `automaticApplication=false`.
- This is deliberately not the mutation step. Evidence and Office task statuses remain unchanged; actual application still needs a separately authorized, idempotent cross-journal transition with crash recovery. No builds or tests were run.
- `prepareEvidenceRecoveryApplication(taskId, transactionId, confirmationNote)` is Phase 1 of a two-phase recovery protocol.
- It re-runs the read-only preflight, requires a clean result and authenticated reviewer, accepts only `confirm-accepted` or `mark-rejected`, and appends a durable `EvidenceRecoveryPrepared` decision with the transaction, disposition, reviewer and explicit confirmation note.
- Duplicate preparation is rejected. Recovery inspection reports `applicationPrepared`, `preparedDisposition` and `applicationCompleted=false`.
- This phase does not change Evidence Ledger review status or Office task status. `manual-investigation`, corrupt journals, changed source files, stale evidence state or any other preflight blocker prevent preparation.
- The second phase that applies the prepared intent is deliberately not implemented yet: it must be idempotent and recoverable if the process stops between Evidence Ledger and Office task updates. A prepared intent is not a completed recovery. No builds or tests were run.
- `inspectEvidenceRecoveryPreflight(taskId, transactionId)` performs a read-only check before any separately authorized recovery application.
- It checks trusted reviewer availability, healthy Evidence Ledger, exact task/transaction match, one recorded disposition, reviewer match, task type/state, bounded unique evidence IDs, original source SHA-256/size integrity, and that each evidence item's latest review status still matches the target transaction.
- `manual-investigation` explicitly blocks status changes. Any missing, duplicate, corrupt, changed-source or stale-status condition is returned as a blocker.
- A passing preflight is only readiness information; `actionPerformed=false` always. It does not authorize an automatic write, and a later application operation must still require explicit BOSS-2 confirmation and handle the cross-store crash boundary. No builds or tests were run.
- BOSS-2 exposes `recordEvidenceRecoveryDisposition(taskId, transactionId, disposition, rationale)` for `confirm-accepted`, `mark-rejected`, or `manual-investigation`.
- A disposition requires the trusted host reviewer identity, a matching task-correlated Evidence Ledger transaction authored under that reviewer identity, a non-empty rationale and a healthy Evidence Ledger.
- Only one disposition may be recorded per transaction. The disposition is appended to the durable Office decision journal through the existing decision observer and appears in subsequent recovery inspection reports.
- Important safety boundary: this batch records the authenticated human decision only. It does not change Evidence Ledger review status or task status, and `confirm-accepted` / `mark-rejected` are recorded dispositions, not completed repairs. A later separately reviewed application step must verify all preconditions before changing either store. No builds or tests were run.
- `inspectEvidenceApprovalRecovery()` is a read-only reconciliation report over the Evidence Ledger and restored BOSS-2 task/decision state.
- It classifies transactions as `correlated-approved`, `orphaned-evidence-review`, or `requires-boss2-reconciliation`, and exposes task ID, transaction UUID, reviewer ID and the matching-decision/task-state flags.
- A corrupt/unreadable Evidence Ledger fails closed and requires manual recovery. The report explicitly declares `readOnly=true` and `automaticRepair=false`; it never changes task or evidence status.
- This provides startup/operator diagnostics, not automatic rollback or an ACID guarantee. BOSS-2 must make an explicit recovery decision after examining the original journals. No builds or tests were run.
- BOSS-2 evidence review batches now carry a transaction UUID, originating task ID and authenticated reviewer ID in the same append-only Evidence Ledger event. The corresponding Office decision rationale records the same transaction UUID.
- `findReviewTransactionsForTask()` exposes durable evidence-side records for startup/recovery reconciliation, and test source checks task/reviewer/transaction linkage.
- This improves forensic correlation and makes orphaned evidence-review batches discoverable. It does **not** make the Evidence Ledger and Office journal an atomic transaction, nor does it automatically reconcile/roll back interrupted approvals. A later recovery coordinator must compare both journals and apply an explicit BOSS-2 recovery decision. No builds or tests were run.
- BOSS-2 can record a provenance review for a set of evidence IDs, assigning each a source-origin group and storing the authenticated reviewer, rationale, timestamp and transaction ID in the append-only Evidence Ledger.
- The evidence approval path ignores caller-supplied `independentlyCorroborated` flags. It counts only evidence with a BOSS-2 provenance-review event and requires distinct reviewed source-origin groups as well as distinct SHA-256 values.
- This records a human-reviewed provenance assertion; it does not cryptographically prove publisher identity, authorship or independence. The reviewer must inspect original publications and source chains. No builds or tests were run.
- BOSS-2 approvals now fail closed unless a trusted host-supplied `ReviewerIdentityProvider` returns a non-empty authenticated principal.
- The principal is bounded and rejects command delimiters/newlines; it is written into the durable decision rationale.
- Single-evidence and recomputed multi-evidence research approvals require the same authenticated principal. Knowledge-approval routing rejects a caller-supplied reviewer label unless it matches the authenticated host principal.
- Test source covers rejection with no provider and acceptance after a trusted test provider is installed.
- Trust boundary: this is an authentication integration interface, not a built-in password/credential system. Production must wire it to the host's authenticated account/session provider. No provider means no approvals. No builds or tests were run.


## Input staging integrity hardening
- After all segments are written, BOSS-3 checks that the original source still exists, retains its original byte size and has the same file-based SHA-256 fingerprint captured before staging. If the source changed during intake, the staging folder is discarded and no descriptor is published.
- The manifest is written to a temporary file and then moved to the final manifest name. The final manifest name acts as the commit marker for a completed staging operation; a crash before publication leaves no apparently complete manifest.
- Automatic restart recovery or quarantine of abandoned staging folders is not yet implemented. Such folders are deliberately not auto-deleted on startup because recovery must preserve potentially useful user data until a separate integrity scanner can classify them.


## Read-only staging recovery inspection
- Command: `STAGING_RECOVERY_STATUS`.
- Scans immediate child folders under the configured BOSS-3 staging root and classifies each as incomplete (no final manifest), structurally valid complete-manifest, or invalid (manifest/schema/segment-size mismatch).
- Checks that segment filenames remain within their staging folder and that each segment exists with the recorded byte size. It does not recompute source SHA-256, decode content, delete, quarantine, or repair anything.
- The command is read-only and reports `automaticDeletion=false`; manual review is required before changing staged data.


## Staging manifest schema v2 content integrity
- New staging manifests use schema version 2 and record a SHA-256 digest for every staged segment, in addition to the original source digest.
- `STAGING_RECOVERY_STATUS` recomputes each segment file digest and compares it with the manifest. A complete-content-verified classification requires matching size and SHA-256 for every segment.
- Legacy schema-v1 manifests remain visible as `legacy-needs-review`: they are not falsely declared content-verified because they lack per-segment digests. They are not automatically modified or deleted.
- The scanner does not reconstruct the original source from overlapping segments or compare the original source path; its guarantee is integrity of staged segment files against their recorded manifest hashes.


## Staging segment sequence and coverage validation (Audit Batch 29)
- Recovery inspection validates the manifest's source byte size, segment window, overlap and computed stride before accepting the segment list.
- The recorded segment count must equal the mathematically expected count for the source length. Every segment must have its expected zero-based index, source offset and byte count; this checks the intended overlap and complete source coverage without loading the original file.
- Existing basename/path containment, file-size checks and schema-v2 SHA-256 checks still apply. Legacy schema-v1 records can be structurally checked but remain `legacy-needs-review` because they lack per-segment hashes.
- This is manifest-to-staged-layout validation. It does not prove the manifest itself was authored by a trusted party, reconstruct the original source, or authenticate the original source path.


## Manifest identity and record-shape hardening (Audit Batch 30)
- Recovery inspection requires the input ID to be exactly 32 lowercase hexadecimal characters and to match the staging folder's identity prefix. The source SHA-256 must be exactly 64 lowercase hexadecimal characters.
- Segment records must use the deterministic filename for their position (`segment_0001.bin`, etc.), exact sequential index, expected offset and expected byte count. This rejects duplicate, reordered or substituted filenames/indices rather than relying only on path basename checks.
- Schema-v2 segment SHA-256 fields must be exactly 64 lowercase hexadecimal characters and match the recomputed file digest. Unknown or malformed digest text fails closed.
- The scan remains read-only. It validates record shape and staged content against the manifest; it does not cryptographically sign or authenticate the manifest itself.


## Consolidated staging recovery hardening (Final source batch)
- Recovery inspection now requires the manifest's recorded maximum input size, segment window and overlap to match the BOSS-3 implementation limits; altered chunking parameters fail closed.
- For committed manifests, the scanner inventories immediate files and subdirectories. Unreferenced segment files, unknown files and nested directories invalidate the staged folder and are listed in the read-only report with counts.
- The final manifest and the exact expected segment files are the only accepted files in a committed staging folder. No cleanup, quarantine or repair is performed automatically.
- This is source-level hardening only. It does not authenticate a manifest signature, guarantee filesystem durability across power loss, or replace Windows builds and runtime tests.
