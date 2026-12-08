# Human Groove Intelligence

## Purpose
Human Groove Intelligence shapes generated MIDI with deterministic, instrument-aware timing and velocity variation. It is designed for the eight existing MIDI tracks and does not host, load, or render third-party instruments.

## Performance modes
- **Machine**: exact step intervals and unmodified base velocity. This is the precision/quantized mode.
- **Hybrid**: applies 50% of the selected profile's timing and velocity variation.
- **Human**: applies the full selected profile variation.

## Instrument profiles
| Profile | Track | Timing default | Velocity range control | Swing default |
|---|---|---:|---:|---:|
| Bass | Bassline | 2 ms | 4 | 51% |
| Pluck | Pluck | 7 ms | 12 | 57% |
| Lead | Synth Lead | 4 ms | 7 | 52% |
| Pad | Pad / Chords | 1 ms | 3 | 50% |
| Drums | Drums / Percussion | 9 ms | 18 | 58% |
| Piano | Piano | 6 ms | 13 | 53% |
| Strings | Strings | 3 ms | 5 | 50% |
| Vocal | Vocal Melody | 5 ms | 9 | 52% |

The profile also applies an internal sensitivity factor, so the same user setting does not affect every instrument equally. Bass and pads remain relatively stable; percussion and plucks can move more.

## User controls
Each track stores its own:
- Mode: Machine / Hybrid / Human.
- Profile: Bass, Pluck, Lead, Pad, Drums, Piano, Strings, Vocal.
- Timing Humanize: 0–25 ms.
- Velocity Humanize: 0–32 MIDI velocity units.
- Swing: 50–75%; 50% is straight timing.

Selecting a profile loads its recommended timing, velocity and swing starting values. The sliders can then be adjusted independently. Settings are stored under each track's arrangement configuration and restored with project state.

## Timing model
The step clock is modified by two bounded components:
1. Alternating swing offset on adjacent steps. The long/short pair offsets cancel.
2. A deterministic micro-timing curve, calculated as the difference between adjacent step jitter values. This makes timing displacement local rather than accumulating a random walk.

The paired jitter differences telescope, so a pair returns to the nominal average duration. The final step duration is clamped to 25–175% of the nominal step to prevent pathological timing.

The generator preserves its local step clock across normal host audio blocks. Host PPQ is used to anchor playback and detect a seek/loop jump; it is not used to re-quantize every audio block, which would erase groove offsets.

## Velocity model
Velocity variation is derived from a stable integer hash of step index and track seed. Repeated playback of the same pattern and settings produces the same accents. Results are clamped to MIDI 1–127. Machine mode bypasses the variation entirely.

## Real-time safety
The groove calculations use fixed arithmetic, bounded loops and immutable lookup tables. They perform no heap allocation, file access, locks, network access, or random-device calls in the audio callback.

## Current scope and limitations
- Groove processing currently shapes the existing step generator's note timing and note-on velocity.
- It does not yet humanize arbitrary imported MIDI files or audio.
- It does not infer phrasing from a recorded performer.
- The track profile is a musical starting point, not automatic recognition of the VST instrument loaded in FL Studio.
- Final validation still requires the Windows CI build/tests and a practical audition in FL Studio/Patcher. Passing CI alone does not certify every third-party instrument's response.
