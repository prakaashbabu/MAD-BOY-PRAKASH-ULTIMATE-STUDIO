# BOSS-1 Virtual Motif Composer

## Research basis

This implementation is an independent workflow inspired by the publicly documented user experience of LvB's X Virtual Music Composer (VMC). It does not copy VMC source code or claim to reproduce its proprietary composing engine.

Primary product material describes VMC as a motif/leitmotif generator: the user chooses musical settings, starts a virtual band, listens to a stream of newly generated phrases, saves a preferred phrase, exports MIDI/WAV, and then chooses instruments, tempo and arrangement in a DAW. Its official product page describes two interdependent but distinct musical themes: a melody/tune and an arrangement/accompaniment linked primarily by harmony. The manual describes motif-to-phrase development, multiple phrases per session, and ARC development modes (Balanced, Random, Algorithm, Variable) plus APD (advanced phrase development).

Sources:
- https://www.virtualmusiccomposer.com/
- https://www.virtualmusiccomposer.com/how_it_works.htm
- https://virtualmusiccomposer.com/buy.htm
- http://virtualmusiccomposer.com/Download/LvBsX_User_MANUAL_V3_ebook.pdf
- https://virtual-music-composer-musical.appstor.io/

Related computational-composition research supports combining explicit musical constraints with stochastic/algorithmic generation, evaluating harmony/consonance, and keeping generated symbolic parts editable. See:
- https://www.sciencedirect.com/science/article/abs/pii/S0957417416300227
- https://www.mdpi.com/2076-3417/14/9/3541

## Implemented in MAD BOY BOSS-1

The PRO VIDYA Creative Workspace now exposes a **GENERATE VIRTUAL MOTIFS** workflow.

- Generate 5–95 phrase candidates in one MIDI session.
- Each phrase receives a newly generated melodic motif; there is no fixed sample-loop or phrase-bank playback.
- Each phrase has a distinct melody track and a separate harmony-linked arrangement track.
- Melody development includes motif restatement, sequence/transposition, inversion, retrograde variation and a tonic cadence.
- Style presets: General, Jazz, Spanish, Gypsy, Folk, Classical and Electronic; styles influence motif contour/repetition and accompaniment progression/voicing.
- ARC modes: Balanced, Random, Algorithm and Variable.
- Pitch modes: Regular (scale-constrained) and Free (occasional chromatic passing tones).
- Melody modes: Simple and Complex (subdivision/passing-note activity).
- Motif modes: Basic (4-bar phrase) and Full (8-bar phrase).
- Optional APD-style phrase development.
- Expanded scale vocabulary includes major, natural/harmonic/melodic minor, pentatonic, Hungarian minor, Spanish, Hindu, double harmonic, Arabic, Gregorian Dorian, Jazz and Blues. The named regional/classical scales are representative presets, not a substitute for source-verified raga, tala or local folk grammar.
- A fresh random seed is stored in the session metadata so a generated session can be reproduced.
- The MIDI contains a conductor track and separate tracks per phrase. A JSON sidecar records the settings, seed, tempo, meter and output path.

## Important scope boundaries

This first implementation generates editable MIDI phrase candidates; it does not yet provide VMC-equivalent live in-app audition, WAV rendering of every phrase, full piano/two-piano orchestration modes, or an automatic human-quality/composer originality guarantee. The user can audition and arrange the generated phrase tracks in FL Studio using their own instruments. A future integrated audition workflow should use the actual Sound Library/virtual instruments rather than fake preview audio.

The algorithm is procedural and constraint-guided, not a trained generative model. It creates new note sequences from the selected scale and settings; musical quality remains subjective and should be reviewed by listening.


## Suno-inspired full-song planning
- Suno's official Song Editor documents section replacement, lyric edits, extension, insertion, reordering, crop/fade and stem extraction. This is a workflow reference, not a claim of Suno model parity.
- SongGen research demonstrates controllable text-to-song generation from lyrics and musical descriptions, with mixed and dual-track vocal/accompaniment modes. MusicGen and long-form latent-diffusion work demonstrate that neural audio generation requires trained token/latent models and dedicated inference resources.
- The new BOSS-1 full-song planner creates an explicit form: Intro → Verse 1 → optional Pre-Chorus → Chorus → Verse 2 → optional Pre-Chorus → Chorus → optional Bridge → Final Chorus → Outro.
- It retains one eight-note motif identity. Chorus returns preserve the hook; verses, pre-chorus, bridge and final chorus transform contour, register and energy.
- Per-bar harmony uses style/prompt-sensitive progressions with phrase and outro resolution. Bass, chord voicings, drum groove, hook and sustained textures are separate editable MIDI tracks.
- Section energy controls note density, velocity, bass activity, drums and texture. A small explicit keyword parser can nudge mood/energy and select GM guide patches (piano, guitar, violin, flute, synth, bass, strings, pad); this is deterministic prompt heuristics, not an LLM understanding the whole prompt. User lyrics can carry section tags; repeated chorus/pre-chorus sections inherit the first supplied lyric block unless individually tagged. The vocal guide uses word-count timing as a rough guide, not phoneme or syllable alignment.
- Export includes conductor/section markers plus vocal/lead guide, hook, bass, harmony, drums and texture tracks. A JSON sidecar preserves prompt, lyrics, seed, meter, key, tempo and MIDI path.
- Actual singing voice synthesis is intentionally out of scope. Optional MusicGen inference supplies short instrumental-only AI audio previews; it does not yet render the complete long-form song as neural audio. The new instrumental preview renderer is a lightweight built-in subtractive/oscillator demo synthesizer, not a SoundFont or commercial GM sound bank. Prompt analysis is deterministic keyword/rule parsing, not an LLM. Demucs stem separation is integrated as an optional local process and requires a separately installed Python Demucs package/model. Section replacement is a sample-rate-aware offline edit with duration matching and configurable crossfades; it is not neural inpainting or semantic re-generation.


## Research references for the Suno-inspired planner
- Suno official Song Editor workflow: https://help.suno.com/en/articles/6141505 (section replacement, lyric editing, extension, insertion/reordering, crop and fades).
- SongGen (arXiv:2502.13128): https://arxiv.org/abs/2502.13128 (lyrics and descriptive conditioning; mixed and dual-track vocals/accompaniment; autoregressive audio-token generation).
- MusicGen (NeurIPS 2023): https://arxiv.org/abs/2306.05284 and https://github.com/facebookresearch/audiocraft/blob/main/docs/MUSICGEN.md (compressed EnCodec token streams and autoregressive Transformer; published model requires trained weights/GPU inference).
- Long-form music generation with latent diffusion: https://arxiv.org/abs/2404.10301 (long temporal contexts and latent diffusion for minute-scale structure).
- MusicWeaver (arXiv:2509.21714): https://arxiv.org/abs/2509.21714 (explicit song-program planning, motif recurrence, bar-level attributes and typed local editing operations).
- Suno does not publish enough model internals to reproduce its architecture exactly. The BOSS-1 implementation is an independent symbolic MIDI song planner inspired by the public workflow and research; it does not synthesize realistic singing or final mixed audio.


## Offline audio editing and preview (non-vocal)
- The full-song MIDI can be rendered to a stereo 24-bit WAV preview. The renderer deliberately omits the vocal/lyric guide track; it synthesizes the remaining MIDI instruments with a lightweight internal oscillator/drum engine. This is for arrangement audition, not a substitute for Sound Library instruments or a production-quality GM synthesizer.
- Prompt analysis extracts explicit style families, mood/energy, groove hints, tempo values such as "92 BPM", and instrument mentions. It is deterministic and inspectable. It does not infer complex semantics or generate language itself.
- Section replacement imports an original audio recording and a replacement recording, maps the replacement duration to the selected source range, and uses edge crossfades while preserving the original recording length. Output is a new WAV; the source is not overwritten.
- Demucs integration runs `python -m demucs -n htdemucs --out <folder> <audio>` and verifies vocals/drums/bass/other outputs. Python and Demucs must be installed separately; CPU/GPU speed depends on the local environment.


## AI instrumental backend (optional local install)
- The workspace now includes an **AI INSTRUMENTAL (MUSICGEN)** action. It runs the bundled `scripts/musicgen_instrumental.py` helper with the user's prompt and explicitly conditions MusicGen for instrumental-only output (no singing, vocals or speech).
- The default model is `facebook/musicgen-small`; PyTorch, Hugging Face Transformers and `soundfile` must be installed in the local Python environment. The pretrained weights are downloaded from Hugging Face on first use, so the first run needs internet and sufficient disk/RAM/VRAM. This optional dependency is not bundled into the VST. The published MusicGen weights are licensed CC-BY-NC-4.0 (non-commercial); obtain separate permission before commercial use. The model card also warns that it is trained primarily on English descriptions and does not perform equally across all musical cultures, so it is not a verified Odia/Sambalpuri folk model.
- MusicGen's published generation context is limited to short clips (this UI currently requests a 30-second preview). It is an AI-generated instrumental sketch, not a full-length Suno replacement. The complete song-form workflow remains available as editable MIDI and the offline WAV preview renderer can audition its arrangement.
- The waveform panel shows a downsampled peak envelope. Drag across it to set the start/end range; then use **REPLACE AUDIO SECTION** to choose a replacement recording. The source is preserved and a new WAV is written beside it.
- Demucs is similarly optional and local. The UI runs the `htdemucs` model through the selected system's `python` command and writes four stems under Documents/MAD BOY PRAKASH/Separated Stems.


## Prompt inference is applied to the arrangement
- When the style selector remains **General**, prompt-inferred genre now selects the harmonic progression family rather than remaining a display-only suggestion. Bossa/swing cues use the Jazz progression; Sambalpuri/Odia folk and acoustic cues use the folk progression; Spanish/flamenco and electronic/EDM cues select their corresponding families.
- Lead GM patch selection follows explicit instrument words first, then the inferred instrument recommendation (for example piano for Jazz, acoustic guitar for Folk/Spanish, strings for Classical, violin for Gypsy). This is symbolic MIDI orchestration, not a neural performance model.
