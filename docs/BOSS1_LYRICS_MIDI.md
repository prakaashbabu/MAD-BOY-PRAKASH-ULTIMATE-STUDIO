# BOSS-1 lyrics-to-MIDI draft workflow

BOSS-1 accepts an explicit lyrics request through the Office worker command channel:

```text
LYRICS|key|scale|BPM|meter|style|language|lyrics|output.mid
```

Example (replace the sample lyric with the user's own text):

```text
LYRICS|C|major|104|4/4|Sambalpuri|Odia|ମୋ ମାଟି ମୋ ଗୀତ|D:\Music\song-vocal.mid
```

The renderer creates separate conductor, vocal, bass, harmony and percussion MIDI tracks. It estimates syllables from Indic script consonants/vowels or Latin vowel groups, distributes them over phrase space, and validates generated note pitch classes against BOSS-2's generic music-rule engine.

Important limits:
- Syllable segmentation is heuristic, not a phonetic/prosody model. Long/short vowels, dialect pronunciation, poetic meter, word stress and singer breath need native-speaker review.
- The Sambalpuri/Odia percussion tracks are editable General MIDI surrogate patterns, not transcribed traditional thekas or authenticated Dulduli/Mardala performances.
- The BOSS-2 rules currently validate generic constraints such as scale membership, phrase contour, role separation and tradition-confidence policy. The Music Vidya source data itself marks the Odia/Sambalpuri curriculum as foundation/research-expansion-required.
- Treat the result as an editable composition sketch, not a finished professional or tradition-certified arrangement.
