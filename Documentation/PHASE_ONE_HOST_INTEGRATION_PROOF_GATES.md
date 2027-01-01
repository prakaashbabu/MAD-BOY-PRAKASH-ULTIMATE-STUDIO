# Phase One Host Integration Proof Gates

This note records the boundary between code that can be completed offline and behaviour that requires the actual host.

## MIDI destinations

The 20 composition buffers and percussion buffer are internal destination queues. The current JUCE 8.0.4 VST3 wrapper exposes one VST3 event output bus and converts the processor's single JUCE MidiBuffer to that bus. It does not expose one VST3 event bus per internal destination. Therefore the 20 internal buffers must not be described as 20 host-visible VST3 outputs. A real multi-bus implementation requires a separately maintained/custom VST3 wrapper or a host-supported routing architecture, plus FL Studio verification; assigning 20 logical tracks or reusing 16 MIDI channels does not satisfy the requirement.

## Native FL Studio Patcher graph

The repository contains a versioned logical routing manifest and setup documentation. Image-Line documents interactive graph editing and preset save/load, but no stable public API or serialization contract for generating arbitrary native Patcher modules and cables. Binary .fst authoring remains blocked until a genuine seed preset can be created and verified in the target FL Studio version. The implementation must not guess the binary format.

## Offline research ingestion

The Music Vidya managed library accepts up to 400 MiB per material, verifies the managed copy against the source size and SHA-256 digest, and keeps deep research opt-in. Local extraction commands remain optional integrations: Poppler, Tesseract, whisper.cpp and Pandoc must actually be installed. Extracted text/transcripts are bounded to 16 MiB so an oversized tool output is rejected instead of being silently ingested.

## Regional music knowledge

Embedded Hindi, Odia and Sambalpuri curriculum files are checked for required dataset identity, modules and HTTPS source references before the knowledge base is marked ready. The source references are carried into the context supplied to the research agent. They are provenance pointers, not proof that every local claim has been independently verified. Raga, tala, sam, vibhag and layakari recognition must remain provisional unless supported by a cited source or performer-verified recording.

## Final acceptance still requiring a Windows / FL Studio host

- Scan and load the VST3 in FL Studio 20.7.2.
- Verify host-visible MIDI routing and destination isolation.
- Verify Patcher graph creation/import, audio return and project save/reopen.
- Verify Sound Library sample audition, SFZ loading and state restoration.
- Verify Poppler/Tesseract/Whisper toolchain with real representative files.
- Verify standalone EXE startup, audio device handling and shutdown.

No build, unit test, CI run or FL Studio acceptance run is claimed by this commit.
