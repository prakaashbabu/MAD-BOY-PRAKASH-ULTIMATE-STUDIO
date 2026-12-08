# FL Studio Native Piano Roll Bridge

## Priority and target host

This is the first active development priority for MAD BOY PRAKASH – ULTIMATE STUDIO. Other feature work remains paused while this bridge is investigated and implemented.

The target host remains FL Studio Signature Bundle 20.7.2. Do not require or assume an upgrade to FL Studio 2024+. The user has authorized choosing the most practical supported workaround rather than waiting for a newer host.

The goal is to use FL Studio's actual Native Piano Roll, not to build a replacement Piano Roll inside MAD BOY.

## User-approved workflow

- SEND TO FL STUDIO PIANO ROLL — transfer selected MAD BOY MIDI parts into FL Studio's actual Piano Roll workflow.
- SYNC NOW — one explicit action after editing is an accepted return-sync fallback. Continuous no-action synchronization is not required if the host does not expose a supported edit notification.
- Avoid routine manual MIDI export/import wherever a tested integration can replace it.
- Automatically discover FL Studio and MAD BOY when both are running; reconnect after restart or connection loss.
- Preserve all eight instrument track identities, MIDI channel/track association, PPQ, note start, duration, velocity, and supported note attributes.
- Keep MAD BOY's internal live MIDI audition and instrument/audio routing intact.
- Apply incoming changes safely during playback; no stuck notes, clicks, abrupt cuts, or audio-thread blocking.
- Never silently load, replace, or select the user's instruments.

## Verified host facts and API boundary

Image-Line's official FL Studio 20.7.2 release notes (18 August 2020) explicitly list MIDI file drag-and-drop import to the Channel Rack and improved MIDI controller scripting. Image-Line's MIDI Controller Scripting documentation states that MIDI scripting was introduced in FL Studio 20.7 onward. Its documented event callbacks include incoming MIDI events, and its Device module can send MIDI messages to a linked output interface.

Official references:
- FL Studio 20.7.2 release notes: https://www.image-line.com/fl-studio-news/fl-studio-20-7-2-released
- MIDI Controller Scripting API: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/midi_scripting.htm
- MIDI Out plugin: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/plugins/MIDI%20Out.htm
- MIDI settings: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/envsettings_midi.htm
- Piano Roll Scripting API: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/pianoroll_scripting_api.htm

Important distinctions:
- FL Studio 20.7.2 supports MIDI Controller Scripting, but the official 20.7.2 release notes do not establish that the later Piano Roll Scripting API is available in that version. Do not assume it is.
- The public MIDI Controller Scripting API documents controller/MIDI events and controller/device functions; it does not document a callback that streams every note edit made with the mouse in the Piano Roll.
- A VST3 plug-in does not own FL Studio's Piano Roll UI and cannot assume direct callbacks for each Piano Roll edit.
- A virtual MIDI cable and MIDI Out route are a candidate transport for note events, not proof that a static Piano Roll can be read on demand. MIDI events emitted during playback can be captured and reconstructed, but playback capture has timing and routing constraints that must be tested.
- The host's documented MIDI drag-and-drop import is a supported fallback for sending MIDI into FL Studio; it is not itself a bidirectional bridge.

## Selected workaround strategy for FL Studio 20.7.2

Use a hybrid file-transfer + virtual-MIDI capture bridge, with a proof gate before full implementation.

### Path A — MAD BOY to FL Studio

1. MAD BOY exports a standards-compliant temporary multi-track MIDI snapshot to a dedicated bridge staging folder. Preserve PPQ, tempo, eight-track identity, note timing, duration, velocity, and supported attributes.
2. The companion detects the completed snapshot using an atomic write/rename protocol and validates its manifest/checksum.
3. Use FL Studio 20.7.2's documented MIDI drag-and-drop import into the Channel Rack as the supported baseline.
4. Investigate a companion-assisted, window-targeted drag/drop action to reduce this to one user action. Do not use blind coordinate automation or modify the FL project file behind the user's back. If safe targeted delivery cannot be proven, retain the documented manual drag/drop fallback and state that clearly.

### Path B — FL Studio back to MAD BOY

1. Prototype a Windows virtual MIDI loopback route.
2. Prototype an FL Studio MIDI Out channel/pattern route that sends note-on/note-off messages to the loopback device.
3. The companion listens on the corresponding virtual MIDI input, records timestamped events, and reconstructs note start, duration, velocity, MIDI channel, and track identity.
4. SYNC NOW requests a bounded capture session. If reliable note capture requires playback, the UI must explicitly show that requirement and the capture status; it must not pretend to read a silent Piano Roll directly.
5. Use dedicated MIDI channels or separately mapped ports to distinguish the eight tracks. Validate collisions, repeated notes, overlapping notes, sustain/pedal events, tempo changes, and loop boundaries.
6. Do not claim this path is complete until a real FL Studio 20.7.2 runtime test proves that MIDI Out events reach the loopback input with correct timestamps and track identity.

### Path C — Native script assistance

Keep a small FL Studio MIDI Controller Script as an optional companion handshake/status/control surface where its documented API helps. It may send/receive controller messages and report connection status. Do not represent it as a Piano Roll note reader or edit-change watcher.

If a later FL Studio version exposes a supported Piano Roll scripting route, it may be added as an optional enhanced adapter; it must not be required for the 20.7.2 baseline.

## Safety and data integrity

- Use a versioned MIDI snapshot protocol with project/session identity, sequence numbers, tempo, PPQ, track IDs, bounded note counts, and checksums.
- Use a per-user local IPC endpoint with restrictive ACLs, protocol versioning, heartbeat, timeout, reconnect, and stale-session cleanup. A named pipe is a candidate; finalize after reliability/security tests.
- Never perform disk I/O, IPC waits, unbounded allocations, or mutex waits inside the audio callback.
- Transfer validated immutable snapshots to the audio thread using double-buffering or an equivalent lock-free handoff.
- Keep bridge failures isolated from MAD BOY's existing generator, audition, and audio routing.
- Detect stale or conflicting snapshots; never silently overwrite newer user edits.
- Never overwrite the FL Studio project or user instrument selections.

## Development phases and exit criteria

### Phase 0 — Prove FL Studio 20.7.2 capabilities
1. Confirm the installed host can load a minimal MIDI Controller Script.
2. Confirm a virtual MIDI loopback device is visible to Windows and FL Studio.
3. Route a test MIDI Out pattern through the loopback and capture note-on/note-off timestamps in a companion proof app.
4. Test all eight track identities using distinct MIDI channels or ports.
5. Test overlapping notes, same-pitch repetitions, tempo changes, loop boundaries, and stop/abort behavior.
6. Verify the documented MIDI drag-and-drop import behavior and preserve an untouched project backup.
7. Record exact pass/fail evidence. Do not infer Piano Roll edit notifications from controller-script callbacks.

Exit: a working host capability matrix and a demonstrated return-capture prototype, or a precise documented failure with the least-manual fallback identified.

### Phase 1 — Transfer protocol
- Define versioned snapshot format and eight-track identity mapping.
- Add round-trip tests for PPQ, tempo, pitch, start, duration, velocity, note attributes, empty tracks, overlapping notes, and large patterns.
- Add conflict detection and explicit ownership/version rules.

### Phase 2 — Companion and IPC
- Implement discovery, handshake, heartbeat, reconnect, timeout, and shutdown.
- Add per-user ACLs and reject malformed/stale payloads.
- Test multiple plug-in instances and stale endpoints.

### Phase 3 — Plug-in integration
- Add bridge controls/status, SEND TO FL STUDIO, and SYNC NOW.
- Add safe snapshot handoff into the MIDI engine.
- Ensure bridge failure cannot interrupt audio or corrupt the project.

### Phase 4 — FL Studio workflow
- Implement validated MIDI staging and the safest supported delivery into the actual Native Piano Roll workflow.
- Implement virtual MIDI capture and note reconstruction if Phase 0 proves it reliable.
- Clearly display when playback is required for capture.
- Add a newer Piano Roll scripting adapter only as an optional enhancement if supported and tested.

### Phase 5 — Validation
- Static tests and protocol unit tests.
- Windows x64 build and existing regression tests.
- Runtime tests in the exact FL Studio 20.7.2 environment.
- Playback stress, reconnect, conflict, and eight-track round-trip tests.
- No feature is marked complete until runtime evidence is recorded.

## Acceptance criteria

The bridge is complete only when demonstrated:
1. FL Studio and MAD BOY discover the correct session and reconnect after restarts.
2. Generated MIDI reaches the actual FL Studio Native Piano Roll workflow.
3. The user can edit notes in FL Studio and return the result with one explicit SYNC NOW action, with a clearly disclosed playback requirement if the capture route needs it.
4. Eight tracks retain identity, timing, PPQ, velocity, and supported note attributes.
5. Reconnect does not duplicate or lose notes.
6. Playback updates are safe, with no stuck notes, clicks, or abrupt cuts.
7. No project data or instrument selection is silently overwritten.
8. Runtime validation passes in FL Studio 20.7.2.

## Current status

- User has authorized proceeding with the best practical workaround while retaining FL Studio 20.7.2.
- User approved one explicit SYNC NOW action as the return-sync fallback.
- Official 20.7.2 release notes confirm MIDI file drag-and-drop import and MIDI controller scripting.
- The hybrid staging-file + virtual-MIDI capture approach is a proposed engineering route; it is not yet implemented or runtime-proven.
- Existing repository FL Studio controller script is for Channel Rack/Mixer routing; it is not a Piano Roll bridge and must remain separate.
- No working Piano Roll bridge or Auto Sync is currently claimed.
