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

## Implementation preparation added

`Source/FI/FIMidiVoiceOwnership.h` now provides a fixed-capacity, JUCE-independent
reference-counted ownership primitive with 80 source slots. Typed mapping
helpers assign IDs 0–19 to snapshot tracks, 20–39 to Step Generators, and 40–79
to percussion pads. Invalid source indices map to the out-of-range sentinel 80
rather than aliasing another producer. The ledger keys ownership by MIDI channel and pitch, tracks repeated notes per source,
emits a Note-Off decision only on the final release, and can release one source
without disturbing other owners. Bounded source-release draining retains keys
that could not fit in the caller's output list for a later drain. Its storage is
statically allocated; it performs no locking or heap allocation.

`Tests/FIMidiVoiceOwnershipTests.cpp` adds isolated unit coverage for shared
owners, same-source retriggers, independent MIDI channels, source release, all 80 reserved owner identities,
bounded source-release draining, typed owner mapping, invalid indices, key-space
boundaries, and a three-producer shared-key case spanning snapshot, Step Generator,
and percussion-pad owner ranges. CMake already discovers `Tests/*.cpp` recursively, so no
project-file edit is needed to include this test.

**Important integration boundary:** this is a tested-by-design primitive and
regression-test source, not yet wired into `FIRealtimeEngine` or the individual
MIDI producers. Existing emitted MIDI can still exhibit the shared-key collision
until the integration layer routes every Note-On/Note-Off through this ledger.

## Integration direction

Next, wire one ledger into the FI realtime MIDI path and use the typed mapping
helpers for snapshot tracks, step generators, and percussion pads. Route all note
lifecycle events through it, including mute/solo/stop/seek cleanup. Preserve
explicit MIDI channel routing. Queue exhaustion must fail safely without
creating an unmatched Note-On.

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
preservation and shared-channel use. The new ledger tests exercise the ownership
primitive in isolation, but the live MIDI engine is not yet integrated with it;
therefore end-to-end collision-safe Note-Off behavior is not established. Build,
automated test execution, and FL Studio/Patcher playback validation remain
required.


## Live routing integration update

FIRealtimeEngine now gathers note lifecycle events from snapshot tracks, StepMidiGenerator composition tracks, and all 40 percussion pads into a fixed-capacity event queue. It sorts events by sample offset (Note-Off before Note-On at the same offset) before applying the 80-owner ledger, preserving the original MIDI channels and sample offsets while avoiding producer-order-dependent ownership updates. A pathological queue overflow emits All Notes Off on all 16 channels and resets the ledger as a fail-safe. This is bounded event staging, not a claim that JUCE MidiBuffer operations are allocation-free end-to-end; build and runtime validation are still pending.
