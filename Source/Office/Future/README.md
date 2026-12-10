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
- Music Vidya Research OFF is an execution gate: BOSS-3 commands remain queued while BOSS-1 and Chamber Assistant continue. Turning Research OFF preserves the active material/task association; after restart the queue defaults OFF and requires explicit user opt-in before BOSS-3 resumes.

## Boundaries
- BOSS-1 and BOSS-3 are deterministic planning/research scaffolds, not generative-AI or automatic web-browsing services.
- Chamber Assistant is restricted to its configured Office root and provides safe file/folder operations plus backup/restore commands. The user-selected Office root is persisted and shared by BOSS-2 journal/snapshot, BOSS-3 evidence and Music Vidya, and Chamber Assistant. Separate BOSS-1 Composer, BOSS-2 Intelligent Core, BOSS-3 R&D, Shared and Backups folders are initialized. Existing legacy Office journal, snapshot, evidence and Music Vidya data are copied into the separated default layout where destination files are absent; original source files remain untouched.
- The journal is an audit trail; recovery uses the latest validated snapshot, not journal replay.
- Research OFF is a BOSS-3 execution gate: queued research remains held while BOSS-1 and Chamber Assistant continue. The queue defaults OFF after restart and requires explicit user opt-in.
- Call OfficeRuntime::tick() and filesystem methods only from a controlled non-audio thread. Never use them in processBlock().
