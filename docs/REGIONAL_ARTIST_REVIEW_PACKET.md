# Regional artist review packet

BOSS-1 treats Odia and Sambalpuri/Kosli profiles as drafts until source-linked
practitioner review has been recorded. This packet is imported from the Office
preset row using **IMPORT ARTIST REVIEW**.

Required JSON fields:

- `tradition`: `odia` or `sambalpuri_kosli`
- `subStyle`, `region`, `languageVariety`, `performanceContext`, `reviewDate`
- `performances`: at least three distinct records, each with `performerName`,
  `sourceEvidenceId`, `sha256`, `region`, `context`, and
  `consentGranted: true`. At least two performers/ensembles must be represented.
- `reviewers`: at least one record with `name`, `qualification`, `scope`,
  `attestation`, and `decision: "approve"`.
- `variantNotes` and `limitations`.

Every `sourceEvidenceId` must already exist in the local BOSS-3 evidence ledger
and its original source must still pass SHA-256 and byte-size integrity checks.
A packet is rejected if any linked source is missing or changed.

The software records the review packet and evidence integrity result. It does
not independently authenticate a reviewer's identity, credentials, consent, or
musical judgement. The UI therefore records **ARTIST REVIEW RECORDED** and
never presents a packet as an independent certification. Different district,
community and performance variants must remain separate rather than being
collapsed into a single synthetic standard.

Audio/tala analysis reports a tempo estimate, beat-accent contour, cycle-length
candidate and subdivision candidate with confidence. These are signal-derived
hypotheses, not a named tala, bol transcription, sam/khali recognition or
artist-verified pattern. A human practitioner must compare them with the
source performance before BOSS-2 promotes any convention to a hard rule.
