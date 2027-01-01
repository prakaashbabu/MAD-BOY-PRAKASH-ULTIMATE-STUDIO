# PRO VIDYA candidate profile formats

Place both optional JSON files under:

%APPDATA%\MAD BOY PRAKASH\Ultimate Studio\Office\

PRO VIDYA loads them during audio analysis. If a file is absent or invalid, acoustic descriptors and structural estimates still run; named candidate matching is skipped.

## Indian classical profiles

File: IndianClassicalProfiles.json

```json
{
  "ragas": [
    {
      "name": "Source-authored candidate name",
      "allowedSwaraSemitones": [0, 2, 4, 7, 9],
      "aroha": [0, 2, 4, 7, 9],
      "avaroha": [9, 7, 4, 2, 0],
      "sourceTitle": "Published raga reference",
      "sourceCreator": "Author or archive",
      "sourceLocation": "Stable URL, page or catalogue identifier",
      "reviewStatus": "reviewed"
    }
  ],
  "talas": [
    {
      "name": "Source-authored tala candidate",
      "matraAccentWeights": [1.0, 0.2, 0.6, 0.2, 0.8, 0.2],
      "samMatraIndex": 0,
      "vibhagStarts": [0, 3],
      "bols": [],
      "sourceTitle": "Published tala reference",
      "sourceCreator": "Author or archive",
      "sourceLocation": "Stable URL, page or catalogue identifier",
      "reviewStatus": "source-backed"
    }
  ]
}
```

Swara values are semitone offsets relative to the selected tonic (Sa), in the range 0–11. Aroha/avaroha are ordered sequences of those offsets. Tala accent weights are normalized 0–1 values, one per matra; samMatraIndex and vibhagStarts are zero-based. Every named raga and tala profile must include sourceTitle, sourceCreator, sourceLocation and reviewStatus (reviewed, source-backed or candidate). Profiles without complete provenance are rejected by the loader and ignored by direct analysis calls. The example is a schema fixture only, not a claim about any named raga or tala.

## Regional acoustic profiles

File: RegionalMusicProfiles.json

```json
{
  "profiles": [
    {
      "id": "unique-source-record-id",
      "tradition": "Source-authored tradition label",
      "style": "Source-authored style label",
      "era": "",
      "languageTags": [],
      "formTags": [],
      "instrumentTags": [],
      "referenceTerms": [],
      "tempoMinBpm": 0,
      "tempoMaxBpm": 0,
      "spectralCentroidMeanHz": 0,
      "spectralCentroidToleranceHz": 0,
      "onsetRateMean": 0,
      "onsetRateTolerance": 0,
      "sourceTitle": "Published source or recording title",
      "sourceCreator": "Publisher, archive or creator",
      "sourceLocation": "Stable archive/page/catalogue location",
      "sourceDate": "",
      "sourceSha256": "",
      "reviewStatus": "source-backed"
    }
  ]
}
```

Allowed reviewStatus values: source-backed, candidate, reviewed. Provenance fields sourceTitle, sourceCreator and sourceLocation are required. A profile match is a similarity candidate based on acoustic descriptors, not proof of language, region, performer, genre or lineage. Do not enter guessed descriptor statistics as if they came from a recording corpus.

## What the current analyzer estimates

- Tonic and observed swara set from spectral pitch/chroma.
- Raga candidate from allowed swaras; aroha/avaroha transition agreement contributes when ordered grammar is supplied.
- Pulse tempo, candidate repeating matra cycle, strongest accent phase as a sam estimate, likely vibhag accent positions, and subdivision density as a layakari proxy.
- Tala candidate only when a matching matra-accent profile is supplied.
- Regional candidate matches only when source-backed/candidate profile descriptors are supplied.

All are heuristic and confidence-scored. Polyphonic mixes, drone-heavy recordings, ornamentation, free-rhythm passages and changing tempo can reduce accuracy. No profile file means no named raga/tala/regional candidate is invented.
