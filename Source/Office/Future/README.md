# MAD BOY PRAKASH – Office Future Modules

This folder is the next Office expansion pack and is designed to sit beside the existing
`Source/Office` BOSS-2 core. CMake already discovers `Source/**/*.cpp` recursively.

## Included
- OfficeWorker: common command/report lifecycle for worker seats.
- Boss1ComposerEngine: composition-brief intake and structured planning scaffold.
- Boss3ResearchEngine: research-question decomposition and evidence planning scaffold.
- ChamberAssistantService: restricted local-folder listing and text preview.
- OfficePersistenceStore: JSON event journal and atomic snapshot file.
- OfficeCoordinator / OfficeRuntime: worker orchestration and BOSS-2 snapshot capture.

## Important implementation boundaries
- BOSS-1 and BOSS-3 are deterministic scaffolds, not connected generative-AI or web-research services.
- Chamber Assistant is read-only. It rejects absolute paths and parent traversal and limits text previews to 1 MiB.
- OfficeRuntime saves BOSS-2 tasks and decisions to a snapshot. Automatic restoration into BOSS-2 is intentionally not exposed yet; that requires validated restore APIs and migration handling.
- The persistence store is not yet wired into every BOSS-2 decision mutation. The runtime snapshot is explicitly saved by calling `saveOfficeSnapshot()`.
- The application must call `OfficeRuntime::tick()` from its non-audio control/message thread. Do not call filesystem operations from the audio callback.
- No GitHub Actions workflow was started by this delivery. Build and test status remains unverified until you run the repository's workflow.

## Basic wiring
Create one `OfficeRuntime` owned by the application-level controller, pass a dedicated assistant folder and a persistence JSON path, delegate tasks through `runtime.boss2()`, and periodically call `runtime.tick()`. Call `runtime.saveOfficeSnapshot()` during a controlled shutdown or explicit save.
