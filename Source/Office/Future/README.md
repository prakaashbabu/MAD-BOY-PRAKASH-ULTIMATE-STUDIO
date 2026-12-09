# MAD BOY PRAKASH – Office Phase 1–4
Integrated Office seats around the existing BOSS-2 task manager.

## Included
- BOSS-1 Composer: deterministic composition brief analysis; broad genre detection; BPM/key/meter hints; section map, track-role plan and production checklist.
- BOSS-2 Intelligent Core: task delegation, correlated reports, review/revision, sequenced decisions and task snapshots.
- BOSS-3 R&D: decomposes research requests into claims and produces an evidence/verification worksheet. Claims remain NOT VERIFIED until evidence is supplied.
- Chamber Assistant: read-only HELP, STATUS, LIST, LIST:<relative-folder> and READ:<relative-text-file> commands within its configured root. Preview cap: 1 MiB.
- Office Runtime: restores the last valid BOSS-2 snapshot at startup; appends a JSONL decision event and saves a snapshot after each BOSS-2 decision.
- Coordinator: processes worker commands on the control/message thread and returns reports to BOSS-2.

## Boundaries
BOSS-1 currently produces an arrangement blueprint; it does not yet generate finished MIDI or audio. BOSS-3 structures research but does not browse or run external experiments. Chamber Assistant is read-only. Filesystem persistence must run on a non-audio thread; never call OfficeRuntime::tick() or snapshot writes from the audio callback.

## Wiring
Own one OfficeRuntime at application/controller scope. Supply a dedicated assistant folder and a persistence JSON path under the application's user-data directory. Delegate through runtime.boss2(), call runtime.tick() from the message/control thread, and use runtime.saveOfficeSnapshot() for a clean-shutdown checkpoint. Startup restoration is automatic.

The configured JSON path stores the append-only decision journal; a sibling .snapshot.json file stores the latest restorable task/decision snapshot. Schema version: 1.
