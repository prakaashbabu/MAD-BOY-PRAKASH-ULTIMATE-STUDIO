# Sound Library and PRO VIDYA music-recognition integration

## Sound Library: real MIDI-triggered instruments

The existing Sound Library sampler is connected to the processor's audio callback and accepts MIDI note, note-off, pitch bend, modulation, channel volume/expression and sustain/sostenuto controllers. It has a 16-voice renderer, transactional region-bank loading, voice stealing, sample interpolation, loops, per-region key/velocity ranges and amplitude envelopes.

### Instrument formats

- SFZ: multi-region SFZ parser; sample paths are resolved relative to the SFZ file.
- SF2: the new reader parses RIFF/sfbk preset, instrument, generator and sample-header tables. It loads the first preset in the bank, resolves its instrument zones, applies key/velocity ranges, tuning, attenuation, pan, root key, sample loop and volume-envelope generators, then extracts PCM16 mono samples into an application cache consumed by the same sampler.
- Audio samples: WAV, AIFF, FLAC, MP3 and OGG as a single-zone playable instrument.
- Preview: supported audio formats can be auditioned without replacing the current MIDI instrument.

The UI file chooser now includes .sf2 and labels the SoundFont path. Factory/plugin formats such as .fst, .fxp, .nki and .nksf remain catalogue-only; they are not falsely advertised as native sampler formats.

### SF2 support boundary

- First preset only (the first phdr record); preset/program selection and MIDI bank/program switching are not implemented yet.
- PCM16 mono sample zones only. Stereo-linked, ROM and non-mono sample types are rejected rather than silently mis-rendered.
- Up to 32 zones, 256 MiB source bank and 512 MiB decoded sample data.
- SF2 modulators, stereo linking, chorus/reverb sends and full mod-envelope/filter/LFO routing are not implemented.
- The decoded WAV cache is stored under the user's application data folder; source bank is not modified.

SF2 structure reference: SoundFont 2 uses a RIFF sfbk container with INFO, sdta and pdta lists, PCM sample data and preset/instrument/sample tables. See https://fileformats.org/audio/instrument/sf2/structure/ and https://soundfont3.pages.dev/routes/2.%20SF%202.04%20Spec/README.

## PRO VIDYA: source-linked MIDI analysis

BOSS-3's MIDI command now routes MIDI events through the BOSS-2 music-recognition engine. It reports note counts and ranges, separates channel-10 percussion from melodic events, and uses ticks-per-quarter timing when present.

Command syntax:

~~~text
MIDI|C:\path\to\song.mid|TONIC=0
~~~

TONIC is the tonic pitch class (0=C, 1=C#/Db, ... 11=B); it must be supplied, not guessed. Omit it to skip raga analysis.

### Implemented recognition layers

1. Scale candidates: existing pitch-class weighted candidates for Bhupali/Bhoop, Yaman, Bilawal, Kafi, Bhairav and Khamaj.
2. Directional raga grammar: new candidate scoring for Bhoop/Bhupali, Alhaiya Bilawal and Yaman using scale compatibility, ascending/descending transitions, pakad subsequence and (where documented) vadi prominence.
3. Tala: existing cycle-length/accent candidate recognition for Keharwa, Dadra, Rupak, Jhaptal and Teentaal, with vibhag starts, taali and khali positions.
4. Layakari: new onset-grid recognition for barabar, dugun, tigun and chaugun from MIDI beat positions.

The recognition output includes confidence and explicit abstention when evidence is insufficient. The grammar templates are deliberately limited to patterns with accessible teaching/reference support; the engine does not turn a scale match into a definitive raga claim.

### Evidence and limits

NCERT's 2026-27 Fine Arts material describes aroha/avarohana, raga/tala, Bhoop and Bilawal examples: https://ncert.nic.in/textbook/pdf/iemr108.pdf. The Alhaiya Bilawal table in the same material gives its vadi/samvadi and characteristic phrase. A specialist Hindustani music teaching reference describes pakad and Yaman's characteristic phrase: https://www.indianmusic.in/downloads/d5694c6845bb4439abb25138180f939f_Hindustani_Music_ThBook1_Eng.pdf.

This is MIDI-derived candidate recognition, not complete audio understanding. It cannot infer a reliable tonic from arbitrary audio, transcribe unpitched/ornamented vocal audio into swaras, verify shruti/meend/gamak, distinguish all gharana or regional variants, identify tabla bols from note numbers, validate a Sam from a performance recording, or establish provenance of an Odia/Sambalpuri folk theka. Channel 10 is treated as percussion only when the MIDI file follows the General MIDI convention. Local performer/teacher verification remains required for regional and oral traditions.

## Verification status

Synthetic tests were added for SF2 RIFF/preset/sample decoding, malformed-bank rejection, raga grammar, dugun and tigun detection, and insufficient/invalid evidence. They are wired into the existing CMake test glob. They have not yet been run in this coding batch. A Windows build and final FL Studio host test are still required before calling the whole product release-ready.
