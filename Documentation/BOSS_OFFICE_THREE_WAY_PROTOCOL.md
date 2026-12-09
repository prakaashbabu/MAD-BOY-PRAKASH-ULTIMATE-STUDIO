# BOSS-1 / BOSS-2 / BOSS-3 Office Protocol

Version: 1.0.0  
Status: Integration contract; implementation must be verified by the C++ test suite.

## Responsibilities
- **BOSS-1 Composer**: creates melodies, lyrics-to-song structures, rhythm and arrangement proposals. Reads approved Music Vidya data.
- **BOSS-2 Intelligent Core**: owns task planning, assignment, review, approval, music-rule evaluation and canonical knowledge updates.
- **BOSS-3 Research**: researches traditions, instruments, terminology and sources; returns evidence, confidence and unresolved questions. Reads Music Vidya data.
- **Chamber Assistant**: local file and office support; does not approve musical or research claims.

## Message lifecycle
1. BOSS-2 creates a task with a stable task ID and optional prerequisite task ID.
2. A task is sent through the existing OfficeCore / OfficeMessageBus transport to one assignee.
3. The recipient returns a report using the same correlation ID.
4. BOSS-2 records the report, checks required fields and reviews it.
5. Only an approved report may be used as an authoritative prerequisite for downstream composition.
6. BOSS-2 may request revision, reassign, retry or cancel; each transition is recorded in the decision log.

## Message envelope
Every inter-agent message should carry: message ID, correlation/task ID, sender, recipient, kind, subject, payload and creation time. Keep the envelope compatible with `OfficeMessage`; do not create a parallel transport.

## Research report format
- question and scope
- findings, separated from interpretation
- source title, publisher/author, URL and access date
- evidence excerpt or concise paraphrase
- confidence: high / medium / low, with reason
- regional or school-specific variation
- unresolved questions and recommended next research

## Composition brief format
- language / dialect and intended audience
- style and regional context
- tempo range, meter / tala and laya
- scale / raga only when justified by the brief
- vocal range and phrase map
- rhythm section and instrument roles
- arrangement sections and transitions
- MIDI / production constraints
- rule-engine evaluation and human-review notes

## Shared-data rules
All agents read the same versioned Music Vidya manifest and curriculum files. BOSS-2 is the canonical editor. BOSS-3 proposes evidence-backed changes; BOSS-1 may submit practical corrections with examples. Changes are not canonical until BOSS-2 reviews and updates the data. Never silently replace regional variants with a generic pan-Indian rule.

## Failure and safety
- Missing or contradictory evidence must be marked, not fabricated.
- Do not infer a raga, tala, instrument tuning or regional provenance from lyrics alone.
- Do not label a MIDI melody as an exact vocal transcription without audio or notation evidence.
- Keep generated creative suggestions distinct from documented tradition.
- Persist decisions and preserve correlation IDs for auditability.

## Current implementation boundary
The repository already contains OfficeCore, OfficeMessageBus, Boss2IntelligentCore, OfficeCoordinator, MusicVidyaKnowledgeBase and Boss2MusicRuleEngine components. This document specifies their intended cross-agent contract; it does not claim that every lifecycle step is wired or runtime-verified. Run the Office and Music integration tests after code changes.
