# PRO VIDYA — 12-Phase Implementation Plan
**Component:** MAD BOY BOSS-3 — Advanced Music Research & Learning Engine  
**Architecture:** keep research, ingestion, processing, model and evidence capabilities inside BOSS-3. BOSS-1, BOSS-2 and Chamber Assistant receive only stable contracts and necessary integration.

1. **Core foundation:** BOSS-3 configuration, capability registry, model registry, speed controller and hardware abstraction.
2. **Universal input:** audio, MIDI, PDF, text, documents and images; streaming intake up to 400 MB per file; source fingerprinting and resumable staging.
3. **High-speed processing:** overlapping segments, bounded parallel workers, CPU/GPU scheduling, checkpoints and resume.
4. **Fundamental audio intelligence:** duration/level, tempo and beat/onset, pitch/melody, chroma/key, timbre/instrument clues, sections and rhythm features.
5. **Advanced music intelligence:** source separation, audio-to-MIDI/transcription, harmony, motif analysis and arrangement understanding.
6. **Indian classical intelligence:** tonic/swara, raga and tala analysis, bols and explicit uncertainty boundaries.
7. **Odia/Sambalpuri intelligence:** regional styles, instruments, forms, reference material and provenance-aware labels.
8. **Document and music-theory learning:** books/PDFs/notation, music theory, audio/MIDI cross-reference, Hindi/English/Odia and page/source references.
9. **AI model intelligence manager:** MOSS-Music, MERT, MT3, Demucs and BS-RoFormer model registration; import/version/compatibility; CPU/GPU backends; quantization/optimization; code and weight license checks.
10. **Evidence and confidence validator:** evidence per result, task-specific confidence calibration, model agreement/disagreement and conflict detection. >=85% eligible for acceptance; 70–84% provisional; below 70% uncertain and blocked from automatic approval.
11. **Music knowledge memory:** music knowledge graph, evidence memory, reusable techniques, raga/tala/instrument relationships, feature/fingerprint cache, SHA-256 duplicate detection, versioning, restart recovery and import/export through Chamber storage.
12. **BOSS-2 integration and reporting:** structured reports with evidence/confidence, approve/reject/follow-up workflow, permanent approved knowledge store and actionable BOSS-1 instructions. BOSS-3 remains independent and never bypasses BOSS-2.

## Progress accounting
Only completed source/documentation changes count. Builds, tests, benchmarks and GitHub Actions remain paused unless the user explicitly authorizes a specific run. A source commit is not a runtime verification claim.

| Phase | Status |
|---|---|
| 1. Core foundation | Initial configuration, hardware probe, CPU worker scheduler, model catalog/registry, status command and schema-v1 persistent settings/restart restoration implemented; real GPU backends and RAM-capacity detection pending |
| 2. Universal input | Streaming intake, manifest reload, BOSS-3 STAGE_INPUT command, resumable manifest-pinned segment verification, bounded 1 MiB recovery-manifest parsing, and overlap-aware reassembly with original-source SHA-256 validation implemented; content extraction and semantic recovery pending |
| 3. High-speed processing | Bounded CPU worker pool, per-job concurrency caps (memory-heavy jobs limited to half the configured workers), segment task queue, per-segment JSON checkpoints, resume from completed segments, status reporting, safe partial-startup cleanup, callback exception containment, lifecycle-locked worker-pool startup during resume, bounded 2 MiB checkpoint parsing, and staged-input SHA-256 verification integration implemented; content-processing adapters and performance tuning pending |
| 4. Fundamental audio intelligence | Existing RMS/peak, autocorrelation pitch, FFT peak candidates and envelope-tempo analysis; chroma/key/onset/timbre descriptor wiring and validated beat tracking remain pending |
| 5. Advanced music intelligence | Added CPU spectral harmony/chord candidates, repeated interval-motif fingerprints, coarse arrangement-region/transition candidates, bounded polyphonic spectral MIDI draft export, and explicit local executable adapter for source-separation tools; trained source-separation and high-quality transcription models remain external/pending |
| 6. Indian classical intelligence | Added tonic hint/automatic pitch-class candidate, relative swara sequence and observed swara-set extraction; raga and tala candidates can only be matched against caller-supplied reviewed profiles. Automatic tala/bol recognition and calibrated raga identification remain pending |
| 7. Odia/Sambalpuri intelligence | Added provenance-validated regional profile schema, audio descriptor matching, Odia-script/Devanagari/Latin character counts and explicit no-match behavior; reviewed regional corpus and validated style models remain pending |
| 8. Document and music-theory learning | Added bounded UTF-8 extracted-text review, Unicode script-range counts, page-indexed multilingual glossary matches, source SHA-256 and structured JSON evidence output. Semantic understanding, translation, OCR and authoritative theory validation are not claimed. |
| 9. AI model intelligence manager | Added local package manifest validation, segment-wise safe relative weight paths, exact size/SHA-256 integrity inspection both at package inspection and activation, explicit BOSS-2-reviewed license allow-list gate, RAM compatibility warning, runtime/GPU fallback reporting and catalog status. No downloads, inference runtime, GPU provider or quantization is activated. |
| 10. Evidence and confidence validator | Added schema-v1 claim/evidence intake, integrity-verified evidence filtering, conservative weighted confidence score, two-source corroboration gate, candidate-label conflict penalty, >=0.85 BOSS-2-review eligibility, 0.70–0.849 provisional and below 0.70 uncertain tiers. The score is not a calibrated probability and never auto-approves. |
| 11. Music knowledge memory | Added append-only JSONL fact events, topic search, per-topic versions, SHA-256 source fingerprint helper, duplicate fact prevention, BOSS-2 approval metadata separation, restart replay, snapshot export and validated merge import. A knowledge fact remains research-only unless an explicit BOSS-2 approver is recorded. |
| 12. BOSS-2 integration and reporting | Added schema-v1 BOSS-3 JSON report envelopes with correlation IDs and mandatory review flags; BOSS-2 parses report metadata, explicitly approves research, can promote facts via BOSS-2-originated BOSS-3 commands, and can dispatch approved findings to BOSS-1 with a prerequisite link and retained report. BOSS-2 preserves machine-readable BOSS-3 service commands and BOSS-1 MIDI/lyrics render commands without appending free-form planning context. BOSS-3 knowledge memory records append-only approval events. Automatic approval remains disabled. |

**Baseline:** 0% at the user's instruction. Raise progress only after a meaningful integrated batch is committed.


**Model installation clarification (2026-12-13):** BOSS-1, BOSS-2, BOSS-3 and Chamber Assistant remain part of one MAD BOY VST/Standalone installation. Only optional large model weights and their compatible inference runtimes are separate PC packages. A model is not advertised as free/usable until its exact code-and-weights license, source, checksum, runtime, hardware requirements and offline redistribution terms are reviewed. No fabricated download URLs or automatic license acceptance are permitted. The current source validates a user-supplied local package but does not yet download, install, or run model inference.
