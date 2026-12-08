# FL Studio Native Piano Roll Bridge

## Priority

This feature is the first active development priority for MAD BOY PRAKASH – ULTIMATE STUDIO. Other feature work is paused while this bridge is investigated and implemented.

The goal is to use **FL Studio's real Native Piano Roll**. Do not build a replacement Piano Roll inside MAD BOY.

## User-approved experience

- **SEND TO FL STUDIO PIANO ROLL** — send the selected MAD BOY MIDI part(s) to the corresponding FL Studio instrument/channel Piano Roll.
- **UPDATE FROM FL STUDIO PIANO ROLL** — retained as a recovery/manual transfer command, not the preferred everyday workflow.
- **Automatic discovery** — the Bridge and MAD BOY should discover each other when both are running.
- **Automatic synchronization** — Piano Roll edits should reach MAD BOY without routine manual export/import.
- **Automatic reconnect** — recover after either side restarts or the IPC connection drops.
- **SYNC NOW** — always available as a manual recovery/force-sync command.
- Preserve all eight track identities, MIDI channels, note timing, note length, velocity, note pan/release where supported, and project PPQ.
- Keep MAD BOY's internal live MIDI audition and instrument/audio routing intact.
- Apply incoming changes safely during playback, avoiding stuck notes, clicks, abrupt audio cuts, and audio-thread blocking.
- Do not silently load, replace, or select user instruments.

## Important host/API feasibility boundary

A normal VST3 plug-in does not own FL Studio's Piano Roll editor and cannot assume it receives a callback for every mouse edit made in that editor.

Image-Line documents a Piano Roll Scripting API that can read/create/modify/delete Piano Roll note data when a Piano Roll script is run. The documented workflow is script-driven; the public reference does not document a general callback fired for every subsequent user edit. FL Studio's separate MIDI Controller Scripting API is event-driven for incoming controller/MIDI events, but its documented modules do not expose a Piano Roll note-change notification stream.

Therefore:
- Do not claim continuous edit-time Auto Sync is implemented merely because a background process can poll a file.
- Do not use blind mouse/keyboard automation as the only mechanism.
- Do not assume the current Piano Roll Scripting API exists in FL Studio 20.7.2. Verify the exact user's installed host version and API availability first.
- A passing static test or CI build is not proof of runtime interoperability with FL Studio.

Official references:
- Piano Roll Scripting API: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/pianoroll_scripting_api.htm
- MIDI Controller Scripting API: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/midi_scripting.htm

## Proposed architecture (subject to proof gates)

### A. MAD BOY plug-in side
- Add a dedicated bridge service outside the audio callback.
- Publish versioned MIDI snapshots for the eight arrangement tracks.
- Receive validated snapshots/commands from the companion.
- Use immutable/double-buffered snapshots or an equivalent lock-free handoff for audio-thread consumption.
- Never perform disk I/O, IPC waits, unbounded allocations, or mutex waits in processBlock.
- Validate project/session identity, sequence number, PPQ, track index, note ranges, and payload size.
- Preserve the current internal generator and live audition path when the bridge is disconnected.

### B. Windows companion
- Discover the plug-in/session through a local IPC endpoint (candidate: named pipe; final choice after security/reliability tests).
- Use a per-user endpoint with restrictive ACLs, protocol versioning, heartbeat, timeout, reconnect, and stale-session cleanup.
- Watch for FL Studio process/session availability; do not infer Piano Roll edits from process presence or project-file timestamps.
- Do not modify the FL Studio project behind the user's back.

### C. FL Studio Piano Roll integration
- Investigate the supported Piano Roll script format/API available in the target FL Studio version.
- The script must exchange note snapshots with the companion using a documented, bounded protocol.
- Preserve channel/pattern association and the selected instrument/channel.
- Any script invocation that is user-triggered is a valid manual fallback, but it does not satisfy the approved no-action Auto Sync requirement.
- Continuous Auto Sync is accepted only after proving a supported mechanism that detects actual Piano Roll edits and transfers them without requiring the user to run a script, export, or import.

### D. Host MIDI input path
- Separately test whether FL Studio's ordinary Piano Roll playback can feed the MAD BOY plug-in's MIDI input reliably.
- This can provide immediate playback audition of edited notes when the pattern is played, but it must not be misrepresented as persistent bidirectional arrangement synchronization.
- Keep incoming host MIDI and MAD BOY-generated MIDI behavior explicit and avoid accidental double-triggering.

## Development phases and exit criteria

### Phase 0 — Host capability proof (first)
1. Confirm exact FL Studio 20.7.2 availability for Piano Roll scripting and relevant APIs.
2. Create a minimal script that reads the selected Piano Roll's note data and writes a bounded snapshot.
3. Create a minimal script that applies a supplied note snapshot to the selected Piano Roll with an undo point.
4. Test whether any supported event/notification mechanism detects edits after the script finishes.
5. Test whether the VST receives Piano Roll MIDI during playback.
6. Record exact pass/fail evidence. If no supported edit notification exists, report that honestly before choosing a fallback.

**Exit:** a verified host capability matrix, not an assumed architecture.

### Phase 1 — Transfer protocol
- Define versioned snapshot format and eight-track identity mapping.
- Add round-trip tests for PPQ, pitch, start, duration, velocity, note attributes, empty tracks, and large patterns.
- Add conflict detection and explicit ownership/version rules.

### Phase 2 — Companion IPC
- Implement discovery, handshake, heartbeat, reconnect, timeout, and shutdown.
- Add authentication-by-user ACL and reject malformed/stale payloads.
- Test two simultaneous plug-in instances and stale endpoints.

### Phase 3 — Plug-in integration
- Add bridge controls/status and SYNC NOW.
- Add safe snapshot handoff into the MIDI engine.
- Ensure bridge failure cannot interrupt audio or corrupt the project.

### Phase 4 — Piano Roll workflow
- Implement SEND TO FL STUDIO PIANO ROLL using only host-supported APIs.
- Implement update/return path.
- Prove continuous edit-time Auto Sync or explicitly document the host limitation and obtain a user-approved alternative before claiming completion.

### Phase 5 — Validation
- Static tests and protocol unit tests.
- Windows x64 build and existing regression tests.
- Runtime tests in the exact FL Studio 20.7.2 environment.
- Playback stress tests, reconnect tests, conflict tests, and eight-track round-trip tests.
- No feature is marked complete until runtime evidence is recorded.

## Acceptance criteria

The bridge is complete only when all of the following are demonstrated:

1. FL Studio starts and the companion becomes available without manual launch.
2. MAD BOY discovers the correct FL Studio session/instance.
3. A generated track opens in the actual FL Studio Native Piano Roll.
4. User edits are detected and reflected in MAD BOY without running a script or exporting/importing.
5. SYNC NOW works as a manual force-sync.
6. Disconnect/restart automatically reconnects without duplicating or losing notes.
7. Eight tracks retain their identities and musical timing.
8. Changes during playback are applied safely with no stuck notes, clicks, or abrupt cuts.
9. No project data or user instrument selection is silently overwritten.
10. Runtime validation passes in FL Studio 20.7.2.

## Current status

- Priority and user-facing workflow approved.
- Repository contains an existing FL Studio MIDI Controller Script for Channel Rack/Mixer routing; that script is not a Piano Roll bridge and must remain separate.
- Existing controller script and Patcher routing work must not be repurposed as if they already provide Piano Roll synchronization.
- Phase 0 host capability proof is the immediate next engineering task.
- No claim of working Auto Sync is made until the Piano Roll edit-detection mechanism is demonstrated in the target host.
