# Regional rhythm intelligence: data contract and current limits

## Tabla bol model

`TablaBolLearningModel` is a local, transparent nearest-centroid baseline. It extracts six normalized descriptors (RMS, peak, difference energy, zero-crossing rate, attack/tail ratio and spectral centroid) from user-supplied audio files. It does **not** contain invented tabla recordings or a pre-trained bol vocabulary.

Create a UTF-8 JSON manifest with audio file paths:

```json
{"samples":[{"file":"D:/TablaDataset/na_01.wav","bol":"Na"},{"file":"D:/TablaDataset/na_02.wav","bol":"Na"},{"file":"D:/TablaDataset/ta_01.wav","bol":"Ta"},{"file":"D:/TablaDataset/ta_02.wav","bol":"Ta"}]}
```

Use several clean examples per label and reserve separate held-out recordings for evaluation. The model refuses low-confidence or ambiguous predictions. This baseline is a starting point, not a validated production tabla recognizer; complex strokes, bayan/dayan combinations, room differences and playing styles need a larger labelled dataset and independent evaluation.

## Named tala reference library

Import JSON with this shape:

```json
{"format":"mbp-named-tala-reference-library","version":1,"talas":[{"name":"Reference name","beatCount":8,"vibhagLengths":[4,4],"accentWeights":[1.0,0.2,0.5,0.2,0.7,0.2,0.4,0.2],"source":"Full bibliographic / institution / edition reference"}]}
```

Validation checks beat count, vibhag sum, accent vector and non-empty provenance. The source string is not independently authenticated. Matching compares accent-profile similarity across circular phase offsets and reports reference-profile similarity only, never a certified tala label. A trusted curated reference corpus and annotated recordings are still required before certification claims are appropriate.

## FL Studio Patcher boundary

The current VST3 integration can emit MIDI and provide a logical routing manifest / setup assistant. The manifest is intentionally not a native `.fst` Patcher preset. No supported public VST3 host API is exposed to a plug-in for editing FL Studio's Patcher graph, selecting arbitrary hosted plug-ins, or rewiring host mixer routes. Therefore the plug-in cannot safely promise full automatic graph editing. The safe workflow remains: user selects instruments in FL Studio/Patcher, MAD BOY supplies MIDI and a routing plan, and the user confirms/creates connections in the host. Never write guessed native Patcher serialization or alter a project file behind the host's back.