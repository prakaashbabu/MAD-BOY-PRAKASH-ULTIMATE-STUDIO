# MAD BOY PRAKASH – Office Runtime Layer

This layer connects the four Office seats through one command path controlled by
BOSS-2. It contains the worker base class, coordinator, persistence store and
application-level runtime.

## Runtime services

- **OfficeWorker** accepts executable commands only from BOSS-2, returns reports
  with the original correlation ID, and answers BOSS-2 status requests with a
  separate StatusUpdate message.
- **OfficeCoordinator** services BOSS-1, BOSS-3 and Chamber Assistant with a
  rotating first-seat order and a configurable per-member command budget.
- **OfficePersistenceStore** maintains an append-only JSON-lines event journal
  and a replaceable JSON snapshot.
- **OfficeRuntime** wires BOSS-2's decision observer to the journal, ticks the
  worker seats, collects their reports, and saves/restores validated snapshots.

## Boundaries

- BOSS-1 and BOSS-3 remain deterministic planning scaffolds; neither is a
  generative-AI service or an automatic web researcher yet.
- Chamber Assistant remains read-only and restricted to its configured folder.
- The event journal is an audit trail. Recovery currently uses the latest
  validated snapshot; it does not replay journal events into task state.
- Call OfficeRuntime::tick() from the application's control/message thread.
  Never perform Office filesystem operations from the audio callback.
- GitHub Actions is user-triggered. A successful source upload does not itself
  mean the Windows build or tests have passed.

## Basic wiring

Own one OfficeRuntime in the application-level controller, provide a dedicated
assistant folder and persistence JSON path, delegate work through runtime.boss2(),
and periodically call runtime.tick(). Call runtime.saveOfficeSnapshot() during
a controlled shutdown or explicit save. runtime.restoreOfficeSnapshot() restores
the most recent validated snapshot.
