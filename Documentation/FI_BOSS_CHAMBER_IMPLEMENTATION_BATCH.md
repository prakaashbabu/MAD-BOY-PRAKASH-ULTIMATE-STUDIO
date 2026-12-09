# FI + BOSS + Chamber implementation batch

This implementation batch adds working local code paths and regression coverage while retaining BOSS-2 as the approval authority.

## BOSS-1 Composer
- Generates a deterministic, bounded offline seed phrase from a composition request (root note, bar count and major/minor intent).
- Emits a versioned `MIDI_NOTE_DATA_V1` proposal in the task report.
- Writes a Standard MIDI File with validated notes, channel and ticks-per-quarter-note.
- FI parses the structured report and applies it only after the matching BOSS-2 task is approved.
- FI Workspace exposes an explicit **APPROVE / APPLY** action; the user action is recorded as the BOSS-2 review note.
- This is a deterministic seed-phrase engine, not a culturally complete arrangement or trained generative model.

## BOSS-3 R&D
- Bounded local ingestion for text/Markdown/CSV/JSON/XML/YAML and Standard MIDI.
- Best-effort PDF extraction for readable uncompressed literal text.
- Audio intake reads supported file metadata and an optional same-name `.txt` transcript.
- Every report includes provenance and limitations for BOSS-2 review.
- Encrypted/compressed PDF streams, font-encoded glyph maps, scanned-page OCR and audio speech recognition are not implemented; no transcript is fabricated.

## Chamber Assistant
- Settings-backed custom root at `chamber.rootPath`, with BOSS1/BOSS2/BOSS3/Shared folders.
- Settings page launches a folder picker on first use and supports changing the remembered root later.
- Settings page imports a chosen file into Shared and exports a file to a user-selected destination.
- File operations are bounded to 64 MiB, reject traversal/out-of-root paths, and never overwrite existing files.

## FI
- Adds a note-level Piano Roll view with 32 eighth-note columns over 16 beats and 24 pitches (C3-B4); clicking adds/removes notes.
- Manual edits are history-backed, lock-aware and published through the immutable FI note snapshot.
- Exports the selected instrument track as MIDI or all active composition tracks as one multitrack MIDI file.
- Keeps the dynamic 20-slot/external-reference ceiling, 40-pad layout and legacy state migration paths.

## Regression coverage added
- BOSS-1 report -> BOSS-2 approval -> FI note application.
- MIDI file generation and selected/multitrack FI MIDI export smoke tests.
- BOSS-3 text and text-based PDF ingestion.
- Chamber custom-root persistence and safe import/export.
- FI Piano Roll note edit, clear and lock-protection.

## Release gates requiring Windows CI/runtime confirmation
- Run Windows JUCE configure/build/test/package on this commit.
- Verify Piano Roll mouse editing and live MIDI routing in FL Studio 20+.
- Verify migration against representative real legacy project files.
- Add OCR and speech-to-text only after selecting an explicit local/online backend and consent model.
