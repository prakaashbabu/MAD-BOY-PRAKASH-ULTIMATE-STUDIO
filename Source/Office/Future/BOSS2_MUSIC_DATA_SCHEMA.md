# BOSS-2 Music Research Data Schema

Every audio reference should store: source ID/URL, title, language, region, style, singer, lyricist, composer, uploader/publisher, release/upload date, BPM, meter, tonic/scale, raga, tala, instrument hypotheses, vocal style, song sections, licence, permission status, allowed uses, attribution, reviewer, review date and regional variant.

## Verification states
- unknown: no analysis performed.
- estimated: automated/listening estimate, not confirmed.
- verified: checked against reliable metadata or qualified human review.
- disputed: sources disagree; preserve alternatives and notes.

## MIDI example fields
Language, style, source/rights, BPM, meter, PPQ, key/tonic confidence, track name, intended instrument, MIDI channel, note range, articulation, transcription/composition/synthetic-demo label.

Keep lead/vocal, bass, harmony, percussion and ornament tracks separate. For vocal MIDI, store syllable-to-note mapping and phrase boundaries when available. Never describe synthetic placeholder MIDI as a transcription of a traditional performance.
