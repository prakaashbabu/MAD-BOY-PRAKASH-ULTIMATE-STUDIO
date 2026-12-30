# Music Vidya Learning & Research System

## Agreed policy
- Material ingest performs lightweight metadata extraction and a preliminary category suggestion only.
- Deep research requires an explicit user action. Upload never starts deep research.
- The user can override a suggested category or create a new one.
- Research OFF prevents queue dispatch. On restart, a previously running queue is restored as Paused; it never resumes heavy work silently.
- Research reports are evidence, not approved knowledge. BOSS-2 validation and explicit user approval are separate gates before a proposal can be published as a BOSS-1 song preset.

## Material intake
The initial backend accepts PDF, common audio (MP3/WAV/FLAC/OGG/M4A/AIFF), MIDI, TXT/MD/CSV and DOC/DOCX/RTF/ODT. It copies source files into the managed library and records file size and SHA-256. The initial category suggestion is intentionally conservative and based on extension/filename hints; it does not claim to identify instruments or musical traditions from audio.

## Categories
Indian Classical; Odia Folk; Sambalpuri Folk; Instrument Techniques; Rhythm & Percussion; Melody/Raga/Scale; Arrangement/Orchestration; Professional Instrumental; Vocal/Lyrics; Music Theory/Textbooks. User-defined categories are persisted.

## Queue
The backend exposes Off/Paused/Running, pending IDs, one-at-a-time item claiming, completion reports and failure checkpointing. The queue state is persisted. Process restart always requires a manual resume.

## Preset governance
Proposals require source material IDs. BOSS-2 validation is recorded separately from user approval. The integration layer must expose only approved proposals to BOSS-1.

## Important implementation boundary
This commit adds the library/queue/proposal backend. It does not yet wire controls into Office View, orchestrate Poppler/Tesseract/Whisper and advanced audio workers, perform full-library research automatically, or publish approved proposals into BOSS-1's live selector. Full polyphonic transcription, source separation, reliable instrument recognition, advanced beat tracking and region-authentic groove verification still require specialist models, curated material and human review.


## UI state and restart safety

The Office research control mirrors the persisted runtime queue state: it displays ON only while the queue is Running, and displays OFF while the queue is Off or Paused. A restored queue remains Paused after application restart and cannot claim a research item until the user explicitly enables Research again. The PROCESS NEXT control is enabled only while the queue is Running and a pending item is available. Automated tests cover the Off and Paused claim gates.
