# Office Phase 2 – four coordinated upgrades

- BOSS-1: Boss1MidiComposer exports an offline multi-track Standard MIDI File (tempo/conductor, lead, bass, harmony and percussion). It is deterministic starter material, not AI audio generation.
- BOSS-2: Boss2WorkflowDashboard reports lifecycle counts, seat workload and the next task needing attention. It is read-only.
- BOSS-3: Boss3EvidenceRegister persists claims, sources, dates, methods, notes and confidence in versioned JSON. Evidence remains pending human review and is never auto-verified.
- Chamber: ChamberProjectService lists, reads and creates allow-listed text files under a configured root. Relative paths are confined, payloads are capped at 1 MiB, and CREATE refuses to overwrite. No delete or arbitrary command execution is provided.

All filesystem operations must run off the audio thread. These services are standalone building blocks; this phase does not wire them into the editor UI or OfficeRuntime. Callers must handle errors and obtain user approval before creating files.
