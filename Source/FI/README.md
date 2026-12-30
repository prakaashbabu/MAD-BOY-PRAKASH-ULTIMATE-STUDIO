# FI — Track Execution and MIDI Delivery

FI is the composition-track workspace for MAD BOY PRAKASH Ultimate Studio.

## Current source implementation

- Up to 20 composition slots. Selecting an external MIDI reference consumes one slot; Vocal/Main Melody does not.
- Eight independently editable song sections with section-specific note arrangements, persistence, bounded 32-version per-track history and undo.
- Track operations: create, duplicate, replace, mute, solo, lock, MIDI channel/instrument label, volume and pan metadata.
- BOSS-1 track requests are routed through BOSS-2. BOSS-1 now returns deterministic, editable MIDI note-event proposals for the selected track role. Tempo, meter, root note, major/minor scale and composition style are passed from FI. The report remains pending until the user approves it through the BOSS-2 review gate; only then are notes applied to FI.
- The BOSS-1 generator uses the deterministic ArrangementComposer engine. Role selection is based on track-name keywords (lead/melody, bass, chords/harmony/keys, percussion/drums). This is an editable draft generator, not an AI performance model or a guarantee of stylistic authenticity.
- External Standard MIDI reference selection, source-track enumeration, MIDI parsing, note extraction and beat-based import into an unlocked FI composition slot are implemented.
- Batch MIDI import now creates one FI slot per note-bearing source track in one rollback-safe operation. It preserves source track names, PPQ beat positions, note lengths, velocities and the source track's single MIDI channel; tempo/name-only conductor tracks are skipped. Mixed-channel source tracks are rejected with an explicit message rather than silently collapsing their channel assignments. Batch import checks the 20-slot budget before changing the project.
- Forty dedicated percussion pads, grouped as LOW, MID, HIGH and FX (ten each), support enable/disable, velocity, step mask, layer and lock state. Pads do not consume composition slots.
- Multi-track MIDI export includes composition tracks and, when enabled, a separate percussion track on MIDI channel 10. Pad indices map in order to General MIDI percussion notes 36–75; each 16-step mask represents one 4/4 bar.
- FI Piano Roll currently displays 16 beats and C3–B4 on a 1/8-note grid. Click empty space to add a note, right-click a note to delete it, drag a note to change pitch/start position, drag its right edge to resize it, and use the mouse wheel to adjust the selected note's velocity. Track lock prevents editing.

## Musical and routing boundaries

- The built-in Odia/Sambalpuri Folk setting is a deterministic draft pattern. It is not a transcription of a verified local performance, tala, bol or artist-specific arrangement. Practitioner review is still required before describing a result as tradition-authentic.
- Major/minor are the current generated scale modes. Other named ragas or regional scales are not yet fully modelled by this simple arrangement generator.
- MIDI export and plug-in MIDI output do not automatically select or instantiate third-party instruments in FL Studio. Assign instruments and verify downstream routing in FL Studio/Patcher.
- External MIDI import converts source note timing to beat-based FI events; SMPTE-timed files are rejected. Tempo-map automation is not yet represented in FI, and mixed-channel tracks must be split before batch import.
- The Piano Roll in this workspace is a focused editor, not the separate advanced Piano Roll component with audio waveform reference, arrangement markers, group selection and extended tools.

## Verification boundary

The source changes and regression tests are committed on the verification branch. Windows Release build, CoreTests, Standalone startup, VST3 host/editor validation and VST3 + Standalone packaging must all pass before this batch is considered validated. A green automated build still does not replace the final manual FL Studio 20+ host check.
