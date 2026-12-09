# FI MIDI Voice Ownership and Note-Off Safety

## Status

Design note for the FI realtime MIDI scheduler. This document records a verified
routing capability and an unresolved same-key overlap hazard. It does not claim
that overlap handling has been implemented or that the plugin has passed runtime
validation.

## Current behavior confirmed in source

- FI supports 20 composition tracks.
- Snapshot tracks carry an explicit MIDI channel (1..16); the scheduler preserves
  that channel rather than assigning a private channel per track.
- The existing routing regression test intentionally places the same pitch on
  multiple tracks, including two tracks sharing channel 10.
- Snapshot pending Note-Off entries currently identify a source track, but the
  emitted MIDI Note-Off is keyed only by MIDI channel and pitch.
- The 40 percussion pads use channel 10 and pitches 36 through 75.

## Hazard

MIDI Note-Off messages do not identify the originating FI track or pad. If two
sources overlap on the same channel and pitch, an earlier source's Note-Off can
silence the shared MIDI key while another source still expects it to sound.
Changing channels automatically is not an acceptable silent workaround because
users may deliberately route multiple tracks to the same FL Studio/Patcher input.

## Required behavior

1. Preserve each track's explicitly selected MIDI channel.
2. Do not emit a Note-Off for a channel/pitch while another active FI source still
   owns that same channel/pitch.
3. Correctly handle overlapping and retriggered notes, including notes that begin
   in later audio blocks.
4. Releasing, muting, solo-excluding, seeking, or stopping one source must not
   silence another source that still owns the same key.
5. Host Stop and transport seek must still release all FI-owned keys.
6. Keep storage fixed-capacity and avoid heap allocation, locks, and blocking work
   on the audio thread.
7. Keep incoming host MIDI intact and do not rewrite user routing.

## Implementation direction

Introduce a bounded, audio-thread-owned voice ownership ledger shared by all FI
MIDI producers (snapshot tracks, step generators, and percussion pads). Ownership
must be keyed by MIDI channel and pitch, with source identity and lifecycle state.
The ledger must define retrigger semantics explicitly and guarantee that the final
owner release emits exactly one Note-Off. Queue exhaustion must fail safely
without creating an unmatched Note-On.

Do not implement a snapshot-only workaround: it would leave collisions between
snapshot tracks, legacy step generators, and percussion pads unresolved.

## Acceptance tests

- Two snapshot tracks, same channel/pitch, different note lengths: the shorter
  note ending must not silence the longer note.
- Same-channel/same-pitch notes beginning in different blocks: no premature
  Note-Off at the first source's end.
- Three sources sharing one key: only the final release ends the key.
- Snapshot track and percussion pad sharing channel 10/pitch 36: ownership is
  coordinated across both producers.
- Snapshot track and StepMidiGenerator sharing a key: ownership is coordinated.
- Muting or solo-excluding one owner does not release a key still owned by another.
- Host Stop and seek release all owned keys without duplicate or stuck notes.
- Capacity exhaustion never leaves an unmatched Note-On.

## Validation boundary

The current source inspection and existing routing tests establish channel
preservation and shared-channel use. They do not establish collision-safe
Note-Off behavior. Build, automated test execution, and FL Studio/Patcher playback
validation remain required after implementation.
