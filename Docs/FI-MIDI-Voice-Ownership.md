# FI MIDI Voice Ownership and Note-Off Safety

## Status

Design and implementation note for the FI realtime MIDI scheduler. The source now stages events from all FI MIDI producers and resolves shared-key ownership in sample-time order. Build, automated test execution, and host playback validation are still pending.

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
that could not fit in the caller's output list for a later drain. The ledger and
32,768-entry event staging array are allocated once when the FI engine is created;
the ownership queue and sort do not allocate in the audio callback. JUCE MidiBuffer
storage may still grow and requires separate profiling.

`Tests/FIMidiVoiceOwnershipTests.cpp` adds isolated unit coverage for shared
owners, same-source retriggers, independent MIDI channels, source release, all 80 reserved owner identities,
bounded source-release draining, typed owner mapping, invalid indices, key-space
boundaries, and a three-producer shared-key case spanning snapshot, Step Generator,
and percussion-pad owner ranges. CMake already discovers `Tests/*.cpp` recursively, so no
project-file edit is needed to include this test.

**Live integration is now present in source:** `FIRealtimeEngine` collects snapshot, StepMidiGenerator, and percussion-pad Note-On/Note-Off events into one fixed-capacity queue. It sorts by sample offset, then processes Note-Off before Note-On at equal offsets, before consulting the ownership ledger. This avoids applying ownership updates in producer iteration order when event timestamps overlap.

## Lifecycle regression coverage

The FI realtime test suite now also exercises StepMidiGenerator-owned composition voices through the shared ledger:

- Muting an active composition track emits its Note-Off at sample offset 0.
- Losing solo eligibility releases the previously active track voice.
- Host transport stop releases an active composition voice.
- A host PPQ seek releases the old voice before the newly positioned pattern continues.

These are regression tests added to source; they are not represented as passing until the Windows build and test job completes successfully.

## Integration details

- Snapshot tracks use owner IDs 0–19; StepMidiGenerator tracks use 20–39; pads use 40–79.
- A reusable scratch MidiBuffer captures each generator’s note events; the engine merges those with snapshot events in a fixed-capacity 32,768-event queue allocated once during engine construction.
- Events are sorted by sample offset and deterministic order. Note-Off is processed before Note-On at an identical offset, allowing seamless same-key retriggers.
- Original MIDI channels and sample offsets are preserved.
- Queue overflow triggers All Notes Off on all 16 channels and resets the ledger as a fail-safe. This is intentionally conservative and may cut unrelated MIDI voices on overflow.
- This staging does not prove end-to-end allocation freedom: JUCE MidiBuffer may grow storage, and the scratch buffer capacity has not yet been profiled.

Do not replace this with a snapshot-only workaround; all three producer families must continue through the same chronological merge.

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

## Production destination-routing regression coverage

`Tests/FITrackOfficeTests.cpp` now includes an integration test that publishes
20 simultaneous FI snapshot tracks, configures the production realtime engine,
and renders through `generateMidiByDestination()`. It asserts that every
composition note appears on its matching indexed output buffer and is absent
from all 19 other composition buffers. The same test enables a percussion pad
and verifies its note appears only in the dedicated percussion buffer, never
in a composition slot.

This test exercises the engine's actual per-destination event dispatch and
voice-ownership ledgers rather than only checking the JUCE wrapper's declared
bus count. It is automatically included by the existing recursive
`Tests/*.cpp` CMake discovery. The test is authored; its compile and runtime
result must be confirmed by the Windows Actions run.

## Validation boundary

The source now includes chronological live routing and regression coverage for two snapshot tracks sharing channel 10/pitch 64, plus a snapshot track and percussion pad sharing channel 10/pitch 36 with different note lengths. These tests are authored but not yet compiled or run. Build, automated test execution, overflow stress testing, and FL Studio/Patcher playback validation remain required.


## Live routing integration update

FIRealtimeEngine now gathers note lifecycle events from snapshot tracks, StepMidiGenerator composition tracks, and all 40 percussion pads into a fixed-capacity event queue. It sorts events by sample offset (Note-Off before Note-On at the same offset) before applying the 80-owner ledger, preserving the original MIDI channels and sample offsets while avoiding producer-order-dependent ownership updates. A pathological queue overflow emits All Notes Off on all 16 channels and resets the ledger as a fail-safe. This is bounded event staging, not a claim that JUCE MidiBuffer operations are allocation-free end-to-end; build and runtime validation are still pending.


## FI workspace batch-import visibility integration

The FI workspace's `IMPORT ALL MIDI TRACKS` control is part of the composition
workspace and must disappear when the BOSS-2 dashboard is shown. It was
previously omitted from the dashboard visibility group, leaving its old
composition-row bounds active while the dashboard was open. The visibility
group now includes the control.

`Tests/validate_fi_workspace_ui.py` checks that batch import is wired to the
atomic FI importer, receives a layout rectangle, is gated by a valid external
MIDI source and available composition capacity, and participates in dashboard
visibility. The Windows workflow runs this validator before configuring the
native build.
