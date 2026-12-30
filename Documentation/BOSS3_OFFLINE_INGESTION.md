# BOSS-3 offline PDF/OCR and audio transcription setup

BOSS-3 now wires a local command-line evidence provider into the Office coordinator. It makes no network requests and does not bundle third-party executables or speech models.

## Bounded large-file handling

PDF and audio lecture sources are accepted up to **400 MiB**. They are passed to local Poppler/Tesseract or whisper.cpp by file path; the application does not load the full source into a `MemoryBlock`. Large PDFs skip the small-file literal-text fallback and require the configured local Poppler/Tesseract provider. MIDI structural parsing remains capped at 16 MiB, while text ingestion and companion transcripts remain capped at 2 MiB to keep their in-memory parsing bounded. The 400 MiB ceiling is inclusive: sources larger than 400 MiB are rejected before extraction. It is a file-size limit, not a promise that every machine can process a file within available time or temporary-disk capacity.

## PDF text extraction
Install Poppler and make `pdftotext` available on PATH. BOSS-3 invokes it with layout preservation. For scanned PDFs, install `pdftoppm` and Tesseract OCR, including the language data files required by the lecture.

Optional environment variables:
- `MBP_PDFTOTEXT`: full path or command name for pdftotext (default: `pdftotext`).
- `MBP_PDFTOPPM`: full path or command name for pdftoppm (default: `pdftoppm`).
- `MBP_TESSERACT`: full path or command name for tesseract (default: `tesseract`).
- `MBP_TESSERACT_LANG`: Tesseract language expression (default: `eng+hin+ori`; if the combined language pack is unavailable, the provider retries `eng`, `hin` and `ori` separately. Install the matching traineddata files for the languages you need).

The OCR fallback rasterizes at most 40 pages at 180 DPI. Extracted text is capped before it is attached to the BOSS-2 review report.

## Audio ASR
Install a local whisper.cpp build and download a compatible multilingual model separately. No model is downloaded by the plug-in.

Required environment variables:
- `MBP_WHISPER_CLI`: full path or command name for `whisper-cli` (default command name: `whisper-cli`).
- `MBP_WHISPER_MODEL`: full path to the local whisper.cpp model file.

The BOSS-3 toolchain status reports the CLI and model separately. A detected
`whisper-cli` executable alone does **not** mean transcription is ready:
`MBP_WHISPER_MODEL` must point to a non-empty local model file. The status
marks audio transcription ready only when both prerequisites are present.
This is a preflight check; actual inference can still fail if the model format,
runtime build or available memory is incompatible.

The provider asks whisper.cpp to auto-detect the spoken language. Language detection and transcription quality depend on the selected model; review Odia, Hindi and specialist music terminology manually before BOSS-2 approval.

## Safety and limitations
- Source size limits remain enforced by BOSS-3: 400 MiB for streamed PDF/audio sources, 16 MiB for MIDI parsing and 2 MiB for text/sidecar content.
- Temporary page images and transcripts are created under the OS temporary directory and removed after extraction.
- A missing executable, model, language pack, timeout or failed extraction returns failure; BOSS-3 retains its explicit limitation notice rather than claiming that transcription happened.
- The executable/model installation is a local machine prerequisite. This repository does not contain Poppler, Tesseract, whisper.cpp or model weights.


## Audio rhythm analysis
The advanced CPU-only audio analyzer also estimates onset strength using positive spectral flux and searches periodicity between 60 and 200 BPM. It reports a tempo candidate, beat period, correlation confidence and onset count. This is a pulse/tempo estimate only; it does not identify tala, sam, vibhag, layakari or a regional rhythmic tradition. Treat it as a reviewable measurement, not a ground-truth label. The regression suite includes a synthetic regular pulse and checks that the estimate is near 120 BPM.


## Audio-to-MIDI tempo consistency
The advanced music analyzer's spectral-flux pulse estimator is reused by its MIDI exporter. When a tempo candidate is available, the exporter writes matching MIDI tempo metadata and converts note boundaries to ticks at that tempo; otherwise it uses an explicit 120 BPM fallback and reports the fallback. This is not a claim of tala recognition or beat-grid correctness for expressive/performed audio.


## Integrated PRO VIDYA audio report
The Office audio analysis path now includes the advanced music-analysis pass in the same result object. It surfaces harmony candidates, repeated interval fingerprints, arrangement-region candidates and a spectral-flux pulse estimate, rather than leaving the advanced analyzer as a standalone class. Audio-to-MIDI export reuses the pulse estimate for tempo metadata and tick conversion, with a clearly reported 120 BPM fallback when no reliable pulse candidate is available. These outputs are heuristic and do not constitute raga/tala recognition.
