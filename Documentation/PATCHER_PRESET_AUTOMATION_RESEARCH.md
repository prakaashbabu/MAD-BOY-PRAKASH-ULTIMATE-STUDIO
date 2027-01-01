# Patcher preset automation research and inspection boundary

## What the format research establishes

The public FL Studio preset research and independent parser implementations establish the outer container format:

- `.fst` uses an `FLhd` header followed by an `FLdt` event-data block.
- Event IDs 0–63 carry one byte, 64–127 carry two bytes, 128–191 carry four bytes, and 192–255 carry a variable-length byte count followed by that payload.
- Common metadata includes event 199 (FL Studio version), 201 (plugin internal name), 203 (plugin display name), and 213 (plugin state).
- Patcher presets are stored as plugin-state presets, but the Patcher Map itself is embedded in plugin-specific state. The generic outer FST parser does not describe the Patcher module/cable schema.

## Real preset sample inspected

A read-only inspection of the public `3_Band_Vocoder.fst` sample in the MysteryPancake preset repository found:

- File size: 49,177 bytes.
- FL Studio version metadata: 21.0.1.3348.
- Plugin identity: Patcher.
- One plugin-state event (ID 213) containing 49,012 bytes.
- The opaque state contains UTF-16LE text such as Patcher Surface labels, `3-Band Vocoder`, `Band 1/2/3`, `Fruity Parametric EQ 2`, `Fruity Peak Controller`, `Fruity PanOMatic` and `Fruity X-Y-Z Controller`.

This proves that useful UI/plugin-name hints can be extracted from the state blob. It does **not** establish the binary records that bind module IDs to connector IDs or cable endpoints. Text occurrence is not proof of a graph node or a connection. The sample was saved in FL Studio 21.0.1, so it is not evidence of compatibility with the project's minimum FL Studio 20.7.2 target.

## Added read-only inspector

`scripts/fl_studio_fst_inspector.py` validates the FLhd/FLdt framing, declared byte lengths, supported file format code, event boundaries and variable-length event sizes. It reports recognized version/plugin metadata and extracts a bounded set of printable UTF-16LE strings from plugin-state payloads. These strings are explicitly labelled hints, not graph data. The tool never writes, repairs, rewrites or fabricates a preset.

Run on a Windows checkout or any machine with Python 3:

```powershell
python scripts/fl_studio_fst_inspector.py "C:\path\to\candidate.fst"
```

Synthetic safety tests are in `Tests/test_fst_inspector.py`. They cover valid framing, Patcher metadata, embedded UTF-16LE text hints, malformed magic, length mismatch, truncated payload, overlong variable-length size and configured file-size limits. These tests are authored but have not been run because automated execution remains deferred until the coding phase is complete.

## Native graph status

**No native Patcher graph generator is claimed.** The inspector can recognize Patcher in the outer metadata and expose embedded text hints, but it cannot decode nested module instances, connector identities, cable endpoints, plugin state versions or graph layout. A generic FST writer that merely emits valid FLhd/FLdt framing would not create a valid Patcher graph.

The next defensible route is to obtain a genuine Patcher preset from the target FL Studio 20.7.2 host, inspect its nested plugin state read-only, then prove each proposed transformation by opening the result in that same host and comparing the loaded graph. Until those conditions are met, the existing JSON manifest remains a logical routing plan only.

## Sources

- FL Studio Patcher manual: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/plugins/Patcher.htm
- pyFLP file format overview: https://pyflp.readthedocs.io/en/stable/architecture/flp-format.html
- pyFLP source and FST format codes: https://github.com/demberto/pyflp/blob/f937126b888ce94271bfea631b89166c74056530/pyflp/project.py
- FST Downgrader format notes: https://github.com/cryst4lpepsi/fst-downgrader
- Read-only FST parser research: https://github.com/daijro/honeydew/blob/f2d8aa2abf9f1349e364bde1d5abd749578ed321/src/project_files/fst.rs
- Inspected example preset: https://github.com/MysteryPancake/FL-Studio-Presets/blob/main/3_Band_Vocoder.fst
