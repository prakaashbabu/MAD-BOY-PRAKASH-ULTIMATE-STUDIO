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
