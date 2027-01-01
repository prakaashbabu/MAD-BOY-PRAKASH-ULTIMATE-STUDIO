# Final integration boundary — Patcher, Sound Library and PRO VIDYA

## Native FL Studio Patcher

The repository now has a logical rack generator and a read-only FST container
inspector. Neither is a native Patcher graph serializer. The inspected public
FST sample exposes the outer FLhd/FLdt container and plugin-state payload, but
does not establish stable node identifiers, connector identifiers, cable
endpoint encoding, or version compatibility with FL Studio 20.7.2.

A native generator must not synthesize those fields from guessed constants.
The safe acceptance path is to obtain a minimal graph saved by the exact target
FL Studio build (two known modules and one cable), decode the plugin-state
structure, then generate a second graph and reopen/save/reopen it in that host.
Until that round-trip succeeds, exports must remain labelled logical plans.

## Sound Library

The processor currently implements in-app audio audition and a MIDI-triggered
sampler for single audio samples and a bounded SFZ subset. SFZ loading stages
all regions before publishing the new bank, checks file/decoded-memory limits,
and preserves the prior bank on decode failure. It is not a general SF2,
VST/AU instrument host, nor a complete SFZ 2.0 implementation. Those formats
must not be shown as supported until implemented and tested.

## PRO VIDYA evidence boundary

The bundled Hindi, Odia and Sambalpuri curriculum files carry source records.
The validator added in this batch checks HTTPS provenance metadata, publisher,
claim scope and access date. It does not prove that each claim is true.

BOSS-2 raga output is a pitch-class scale-family candidate with an explicit
tonic, not raga identification. Its NCERT citation provides introductory
framework context and does not validate the illustrative interval templates.
Tala output is a provisional percussion accent-pattern candidate with caller
supplied sam alignment; it does not identify bols, gharana variants or layakari.
Sambalpuri remains marked FOUNDATION_RESEARCH_EXPANSION_REQUIRED and requires
field recordings, regional comparison and performer/teacher review.

## Final verification still required

- Run the Python provenance and FST inspector tests.
- Build VST3 and Standalone on Windows with JUCE 8.0.4.
- Load the plugin in FL Studio 20.7.2+ and exercise MIDI, audio return, save/reopen.
- Validate any native Patcher preset by opening and re-saving it in the exact host.
- Test Sound Library sample/SFZ note-on, note-off, sustain, pitch bend, velocity,
  loops, state restore and failed-load rollback in the built plugin.
