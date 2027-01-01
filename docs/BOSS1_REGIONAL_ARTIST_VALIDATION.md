# BOSS-1 Regional Artist Validation Gate

The current Odia and Sambalpuri/Kosli profiles are editable starting templates,
not certified transcriptions or a professionally validated regional composition
engine. The software must not promote a regional convention to a hard rule only
because a file name, instrument label, or one extracted text passage mentions it.

## Required review packet

For each proposed regional preset, collect and retain:

- Region, district/community, performance context, genre/sub-style and language variety.
- Performer/teacher name or credited ensemble, consent and source provenance.
- At least three independent representative performances where practical, with
  tempo range, tala/cycle, subdivision, accent map, phrase lengths and instrument roles.
- Notated/transcribed examples checked against the source audio by a qualified
  practitioner; uncertain passages remain marked uncertain.
- Separate variants rather than averaging distinct local traditions into one rule.
- Review date, reviewer identity/credentials as supplied, disagreements and revision history.

## BOSS-2 evidence and conflict policy

1. Keep each extracted source and its SHA-256 digest in the evidence ledger.
2. Separate an observation from an interpretation and from a proposed generation rule.
3. Compare claims only when they refer to the same region, context, instrument,
   rhythmic layer and terminology. Apparent contradictions across different
   sub-styles are variants, not necessarily errors.
4. If equally relevant sources disagree, mark the claim NEEDS_FOLLOW_UP; do not
   silently choose the newest, loudest, or most frequent source.
5. Record the competing statements, supporting source IDs, confidence and
   rationale. A qualified human reviewer selects a variant or keeps both.
6. BOSS-2 can approve generic software behavior and user-created templates.
   Regional authenticity remains ARTIST_REVIEW_PENDING until an identified
   practitioner signs off on the review packet.

## Release gate

The Office preset UI's local APPROVE PRESET action means only that the user
approved a reusable template. The saved JSON explicitly retains the
artist-review-pending status; it is not an artist certificate. BOSS-1 output remains
a draft until the required evidence and human review are complete.
