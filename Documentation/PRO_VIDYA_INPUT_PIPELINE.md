# PRO VIDYA — Universal Input Pipeline
## First implementation slice
Boss3InputManager is the BOSS-3-only intake boundary. It accepts audio, MIDI, PDF, common document formats, images and text. It rejects empty, unsupported and over-limit files before staging.
- Maximum source size: 400 MiB (400 × 1024 × 1024 bytes).
- Segment window: 8 MiB.
- Overlap: 1 MiB between adjacent segments.
- Read/write buffer: 256 KiB.
- SHA-256 is calculated using the file-based JUCE API; no whole-file MemoryBlock is allocated by this class.
- Each input receives an isolated directory and JSON manifest containing source identity, size, hash, segment offsets and sizes.
- Failed staging removes the incomplete input directory.

The manager performs intake and segmentation only. It does not claim PDF extraction, OCR, transcription, MIDI interpretation or musical understanding. Those processors consume staged segments in later phases.

## Integration boundary
Call stage() from a controlled non-audio thread. Never call it from AudioProcessor::processBlock(), a real-time MIDI callback or a UI paint callback. The original source is not modified.

## Next integration work
1. Wire the manager into BOSS-3 command dispatch without blocking the audio thread.
2. Replace legacy 64 MB evidence and learning limits with streaming fingerprints and staged references.
3. Add resumable segment manifests and bounded worker scheduling.
4. Add format-specific extraction adapters and evidence-ledger linkage.
