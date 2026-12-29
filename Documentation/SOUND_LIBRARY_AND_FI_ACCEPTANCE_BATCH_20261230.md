# Sound Library and FI Acceptance Batch — 2026-12-30

## Branch and safety
- Branch: `build/verify-windows-final-20261218`
- Main remains `8eeedce751d5f570f028ee9a94918a5497b4d185`; do not merge PR #196.
- This batch adds a local-first Sound Library index without changing user instruments or host routing.

## Sound Library UI added
- Choose a local folder and persist its path in the plug-in project configuration.
- Recursively index supported audio, MIDI and preset files: WAV, AIFF, FLAC, MP3, OGG, MID/MIDI, SF2, SFZ, FST, FXP, FXB, NKI and NKSF.
- Cap the index at 5,000 matching files and display at most 500 search results.
- Search operates on the cached index, so typing does not rescan the folder tree.
- The UI explicitly identifies this as a catalog only. It does not preview, load or replace samples, presets or instruments.

## Existing FI coverage confirmed by source tests
- 40 individually configurable pads, including LOW/MID/HIGH/FX layers, velocity, step masks, lock behavior and schema round-trip persistence.
- Enabled percussion export on MIDI channel 10.
- Eight independent song-section arrangements with save/restore tests.
- 20 composition slots and external-reference slot ceiling tests.
- Batch MIDI import: every note-bearing source track gets a separate FI slot; conductor-only tracks are skipped, mixed-channel tracks are rejected, capacity is preflighted, and a failed conversion rolls the complete batch back.
- Piano Roll edits, section switching, BOSS-2 approval and undo paths have regression coverage.

## Still not accepted as complete
- The Sound Library is an index, not an instrument/sample loader, audition player, tag database or preset manager.
- MIDI batch import does not implement tempo-map automation or mixed-channel track splitting; SMPTE timing is rejected.
- Preferences still need a complete persisted settings surface; an online/offline switch must be wired through every network-capable backend before it can be represented as a true master switch.
- PRO VIDYA still needs real target-PC validation of Poppler, Tesseract, Whisper binaries and model weights, plus independent musical pitch/rhythm/tala analysis validation.
- BOSS-2 evidence-ledger and restart recovery still need representative real-source acceptance.
- FL Studio routing remains a single plugin MIDI stream with channel tags, not 20 independent destination buses. Native Patcher graph creation/inspection and actual downstream audio return remain unverified.
- Final Windows CI for this batch and manual FL Studio 20+ host acceptance are pending.

## Validation discipline
- Do not mark the product release-ready until Windows configure/build, CoreTests, Standalone startup, VST3 host/editor validation and VST3 + Standalone packaging pass on the same latest commit.
- The final manual FL Studio host check remains a single consolidated user-PC session after automated validation.
