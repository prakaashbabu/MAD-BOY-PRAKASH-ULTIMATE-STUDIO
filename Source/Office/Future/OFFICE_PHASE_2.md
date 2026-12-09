# Office Phase 2 – integrated services

All four Phase 2 services are now reachable through `OfficeRuntime`:

- **BOSS-1 MIDI composer:** call `exportCompositionMidi(...)` to create an offline multi-track Standard MIDI File (tempo/conductor, lead, bass, harmony and percussion). This is deterministic starter arrangement material, not AI audio generation.
- **BOSS-2 workflow dashboard:** call `workflowReport()` for a read-only lifecycle, attention and workload report.
- **BOSS-3 evidence register:** use `evidenceRegister()` to add, save, load and report claims, sources, dates, methods, notes and confidence. Human review remains required; nothing is automatically verified.
- **Chamber project service:** use `chamberFiles()` to list, read and create allow-listed text files under the configured assistant root. Relative paths are confined, payloads are capped at 1 MiB, and CREATE refuses to overwrite.

The runtime facade is the integration point; callers should invoke filesystem and MIDI export methods from the UI/message thread, never from the audio callback. `Tests/OfficePhase2IntegrationTests.cpp` covers the service connections and core file/MIDI behavior. The editor UI is not yet wired to these APIs.
