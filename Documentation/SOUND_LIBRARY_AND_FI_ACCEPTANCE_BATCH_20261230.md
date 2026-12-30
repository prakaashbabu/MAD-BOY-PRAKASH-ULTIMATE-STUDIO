# Sound Library and FI Acceptance Batch — 2026-12-30

## Branch and safety
- Branch: `build/verify-windows-final-20261218`
- Main remains `8eeedce751d5f570f028ee9a94918a5497b4d185`; do not merge PR #196.
- This batch adds a local-first Sound Library index without changing user instruments or host routing.

## Sound Library UI added
- Choose a local folder and persist its path in the plug-in project configuration.
- Preview supported audio files through the plug-in main output with Play/Stop controls. The preview decoder accepts mono/stereo files, up to 120 seconds and 256 MiB, and resamples by linear interpolation to the host sample rate.
- Preview loading is performed off the audio callback; the callback reads from a double-buffered slot and mixes at a fixed gain. This is audition only and does not load a sample into an FL Studio instrument.
- Recursively index supported audio, MIDI and preset files: WAV, AIFF, FLAC, MP3, OGG, MID/MIDI, SF2, SFZ, FST, FXP, FXB, NKI and NKSF.
- Cap the index at 5,000 matching files and display at most 500 search results.
- Search operates on the cached index, so typing does not rescan the folder tree.
- The UI explicitly identifies this as a catalog only. It does not preview, load or replace samples, presets or instruments.

## Existing FI coverage confirmed by source tests
- 40 individually configurable pads, including LOW/MID/HIGH/FX layers, velocity, step masks, lock behavior and schema round-trip persistence.
- Enabled percussion export on MIDI channel 10.
- Eight independent song-section arrangements with save/restore tests.
- 20 composition slots and external-reference slot ceiling tests.
- Batch MIDI import: every note-bearing source track gets a separate FI slot; conductor-only tracks are skipped, mixed-channel tracks are split into channel-specific slots, capacity is preflighted, and a failed conversion rolls the complete batch back.
- Piano Roll edits, section switching, BOSS-2 approval and undo paths have regression coverage.

## Still not accepted as complete
- The Sound Library indexes local files and supports in-app audio audition through the plug-in's main output. Actual loading/instantiation of audio into FL Studio instruments, sample-to-instrument loading, tag database and preset management remain unimplemented.
- MIDI batch import does not implement tempo-map automation; SMPTE timing is rejected.
- Preferences still need a complete persisted settings surface; an online/offline switch must be wired through every network-capable backend before it can be represented as a true master switch.
- PRO VIDYA still needs real target-PC validation of Poppler, Tesseract, Whisper binaries and model weights, plus independent musical analysis validation. Raga/tala/sam/vibhag/layakari values are heuristic candidates pending representative recordings.
- BOSS-2 evidence-ledger and restart recovery still need representative real-source acceptance.
- The FL Studio companion bridge supports a preview/confirm/rollback-safe batch of up to 20 selected Channel Rack instruments, assigning each to a distinct consecutive Mixer Track. This is 20 downstream audio Mixer routes, not 20 independent MIDI output buses from the VST3.
- A native FL Studio VFX Script helper now exposes 20 Patcher Event outputs by configurable note-pitch zones. It still requires the user to activate outputs and connect cables in Patcher; it does not create the native graph automatically.
- Final Windows CI for this batch and manual FL Studio 20+ host acceptance are pending.

## Validation discipline
- Do not mark the product release-ready until Windows configure/build, CoreTests, Standalone startup, VST3 host/editor validation and VST3 + Standalone packaging pass on the same latest commit.
- The final manual FL Studio host check remains a single consolidated user-PC session after automated validation.


## PRO VIDYA audio tempo and MIDI export update
- The advanced audio analyzer now shares one spectral-flux/autocorrelation tempo estimator between analysis and Audio-to-MIDI export.
- Exported MIDI tempo metadata and note tick positions now use the detected tempo candidate when confidence passes the estimator threshold; if no candidate is available, export explicitly falls back to 120 BPM and reports that fallback.
- This remains a general pulse estimate, not tala/sam/vibhag/layakari recognition.


## Latest PRO VIDYA integration batch
- Advanced harmony, motif, arrangement and spectral-flux pulse analysis is now included in the regular OfficeAudioAnalyzer result used by PRO VIDYA audio reports.
- Audio-to-MIDI export now uses the same estimated tempo for MIDI tempo metadata and note tick conversion, with a reported 120 BPM fallback when the pulse estimator cannot produce a candidate.
- Regression tests cover a synthetic 120 BPM pulse, the integrated audio-report path, and presence of tempo/note events in exported MIDI.
- This still does not claim raga, tala, sam, vibhag or layakari recognition.


## Integrated Indian-classical and regional audio descriptors
- The regular OfficeAudioAnalyzer result now also carries Indian-classical tonic/swara candidates and regional acoustic descriptors.
- PRO VIDYA estimates raga phrase-grammar agreement when a profile supplies aroha/avaroha, repeating matra-cycle length, likely sam phase, vibhag accent positions and layakari subdivision density.
- User-supplied profile files are loaded automatically from the Office data folder. Raga/tala profiles use IndianClassicalProfiles.json; regional profiles use RegionalMusicProfiles.json.
- Regional profile status may be reviewed, source-backed or candidate; provenance is mandatory, but an external expert-review flag is no longer a blocker. Candidate status and acoustic confidence remain visible.
- These are heuristic acoustic candidates, not authoritative raga/tala/regional identification. Source-backed Odia/Sambalpuri profiles and representative recordings improve matching; practitioner review is optional validation, not a development gate.


## FL Studio 20-destination routing bridge update
- The optional controller script maps up to 20 selected supported Channel Rack instruments to 20 distinct consecutive Mixer destinations, starting at the currently selected Mixer Track.
- Preview remains non-mutating; Apply revalidates selection, plugin identity, channel type and original routes; creates an Undo point; verifies each new route; and rolls back/validates prior routes on partial failure.
- Mock callback tests cover the 20-instrument mapping and reject batches above 20. This is an audio Mixer routing improvement only; it does not solve VST3 multi-stream MIDI output or native Patcher graph editing.


## User profile files for PRO VIDYA
- Create %APPDATA%/MAD BOY PRAKASH/Ultimate Studio/Office/IndianClassicalProfiles.json for raga/tala candidate definitions.
- Create %APPDATA%/MAD BOY PRAKASH/Ultimate Studio/Office/RegionalMusicProfiles.json for regional acoustic profile definitions. Use reviewStatus values source-backed, candidate or reviewed; include source title, creator and location.
- Exact JSON fields and validation rules are documented in Documentation/PRO_VIDYA_PROFILE_FORMATS.md.
