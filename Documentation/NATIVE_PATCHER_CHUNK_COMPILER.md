# Native Patcher chunk inspection and host-compiler path

## New reverse-engineering evidence

The public Orchard Studio research project documents a native Patcher preset decoder based on FL Studio's own factory presets. Its research describes the Patcher nested record envelope as:

\`[chunk_id:i32][payload_size:i32][reserved_zero:i32][payload]\`

Records with chunk ID \`0\` contain nested records. The research also identifies the factory Default preset's From FL Studio / To FL Studio nodes, an audio connection, the Control Surface record, and distinct generator/effect port flags and I/O positions.

References:
- https://github.com/coderroleggg/orchard-studio/blob/main/docs/research/fx/patcher.md
- https://github.com/coderroleggg/orchard-studio/blob/main/docs/research/gen/patcher.md
- https://github.com/coderroleggg/orchard-studio/blob/main/src/model/fx/plugins/patcher/graph.ts

This is stronger evidence than the generic FLhd/FLdt container description. It is not yet a complete native writer specification: the public research documents the envelope and graph semantics, but does not publish the ignored local chunk-walker source or a complete, versioned mapping for every module, connector, cable and hosted plugin-state record.

## Added read-only tool

\`scripts/patcher_chunk_inspector.py\`:
- Validates the outer .fst container with the existing FST inspector.
- Requires Patcher identity in the preset metadata.
- Extracts a selected plugin-state event (213).
- Walks nested chunk ID 0 containers using bounded recursion and chunk-count limits.
- Preserves unknown non-zero chunk IDs as opaque leaves and reports only bounded hex/text hints.
- Can optionally extract the selected opaque state blob for further analysis.
- Never rewrites or fabricates a preset.

Example:

\`\`\`powershell
python scripts/patcher_chunk_inspector.py "C:\\path\\to\\Patcher.fst" --state-out build\\patcher-state.bin --output build\\patcher-chunks.json
\`\`\`

## Host-native compiler plan

The eventual compiler should be a two-stage tool:

1. **Offline graph compiler:** encode the verified Patcher chunk records for the requested module nodes, connector activation flags, cables, positions and hosted plugin states. Unknown records must be preserved byte-for-byte.
2. **FL Studio host validation:** open the generated preset in the target FL Studio version, verify the visible Map nodes and cable endpoints, save it again from FL Studio, and compare the host-resaved graph with the requested graph.

A preset is not considered generated successfully until the host round-trip passes. The current tool is deliberately an inspector, not a writer. Module chunk IDs, connector/cable payload schemas, plugin state encoders and a verified 20.7.2 round-trip remain required before writing native graphs safely.

## Validation

Synthetic tests are in \`Tests/test_patcher_chunk_inspector.py\`. They cover nested containers, opaque leaves, malformed lengths, reserved fields, recursion and chunk-count limits. The tests are wired into the final Windows workflow but have not been run yet, per the project's deferred final-validation workflow.
