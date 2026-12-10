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
- BOSS-1 and BOSS-3 are deterministic planning/research scaffolds, not generative-AI or automatic web-browsing services.
- Chamber Assistant is restricted to its configured folder and supports bounded text LIST/READ/CREATE_DIR/WRITE commands plus explicit file import/export. Existing files are never overwritten; path traversal is rejected.
- The user-selected Chamber root is coordinated with BOSS-3's evidence ledger. When the root changes or is restored from settings, the ledger follows the BOSS3 folder and its existing JSONL history is copied if the destination ledger does not yet exist.
- The journal is an audit trail; recovery uses the latest validated snapshot, not journal replay.
- Call OfficeRuntime::tick() and filesystem methods only from a controlled non-audio thread. Never use them in processBlock().
