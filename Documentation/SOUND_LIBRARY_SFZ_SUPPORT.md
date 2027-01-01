# Sound Library SFZ Support

## Implemented subset

The Sound Library can load an SFZ preset containing up to 32 independent regions. Each region has its own sample file, inclusive MIDI key range, root note and volume. A MIDI note selects the first matching region; notes outside every region are ignored. Velocity zones can split the same key range into soft and hard sample layers. Each voice retains its selected region for the full note lifetime, including release.

Supported region opcodes:
- `sample` — relative audio sample path (quoted paths may contain spaces)
- `lokey` and `hikey` — MIDI number or pitch name (for example `C4`, `F#3`, `Db4`)
- `pitch_keycenter` — region root note
- `lovel` and `hivel` — inclusive MIDI velocity range (0–127), enabling soft/hard sample layers
- `volume` — region gain in dB, bounded to -60 through +12 dB

The parser handles multiline opcodes and `//` and `/* ... */` comments. It validates every referenced sample before the preset is committed to the live sampler bank.

## Sound Library UI integration

- The local Sound Library can select an indexed `.sfz` preset and send it to the instrument loader.
- The direct instrument file chooser includes `.sfz` alongside supported audio samples.
- Selection feedback and the load action label distinguish audio samples, SFZ instruments, MIDI files and catalog-only preset formats.
- `PREVIEW AUDIO` remains audio-file-only; selecting a non-audio file stops any previously playing preview and explains the correct action.
- SF2, FST, FXP/FXB, NKI and NKSF remain catalog-only formats.

## Safety and resource limits

- SFZ document: 1 MiB maximum.
- Regions: 1–32.
- Each sample file: 256 MiB maximum.
- Total source files: 512 MiB maximum.
- Total decoded float audio: 512 MiB maximum.
- Each sample: at most 2 channels and 120 seconds, with sample rates from 8 kHz to 384 kHz.
- The audio callback uses a reader counter and the loader only replaces the fixed region bank after the callback has released it.
- A failed load leaves the previous instrument bank available; it is not partially replaced.

## Explicit limitations

This is a bounded SFZ subset, not full SFZ 2.0 compatibility. Group/global inheritance, envelopes, filters, round-robin, key switches, looping, sample offsets and other unlisted opcodes are not implemented. Unsupported region opcodes are rejected rather than silently approximated. SF2, FST, FXP/FXB, NKI and NKSF are catalogued but are not loaded as instruments by this implementation.

The Windows CI build and parser tests do not replace the final FL Studio 20.7.2+ audition and save/reopen acceptance test.
