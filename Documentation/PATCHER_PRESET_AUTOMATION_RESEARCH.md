# Patcher Preset Automation – Research and Blueprint

## Verified Patcher capabilities

The official Patcher manual confirms that users can add plugin/effect/Control Surface modules from the Map context menu, activate connectors, create Event/Audio/Parameter links, and save or load Patcher presets through the wrapper preset menu. VFX Script can transform incoming MIDI notes/automation inside an existing graph. It is not an API for creating modules or cables.

## Version 2 logical routing manifest

The shared manifest is `PatcherTemplates/standard_instrument_rack.json`. Version 2 adds:
- Capacity policy: 1–16 instrument slots, with four as the default example.
- Explicit user ownership of plugin selection; unresolved plugin references remain null.
- Routing groups to keep an instrument's audio return associated with its declared group.
- Clear separation between Patcher audio-return intent and FL Studio Mixer Track assignment (the manifest does not define Mixer Track numbers).
- Mandatory preview, explicit apply confirmation, pre-apply project/routing snapshot, preservation of existing plugins/presets and unrelated routes, and rollback on partial failure.

The validator also runs negative tests for missing Event input, missing Audio return, duplicate node IDs, unknown endpoints, duplicate instrument slots, and duplicate link IDs.

This is a logical blueprint only. It is not an Image-Line .fst file and cannot be loaded into Patcher. Connector labels are abstract; actual plugin connector names and availability must be checked per plugin.

## Native preset automation proof gate

The public Patcher manual documents the user-facing save/load process but does not publish a stable, supported schema/API for programmatically authoring arbitrary Map modules and cables. Therefore:
1. Do not generate or patch binary .fst files by guessing their internal structure.
2. Create a seed Patcher preset manually in the target FL Studio version only when a real FL Studio test environment is available.
3. Preserve that seed preset unchanged as a golden fixture.
4. Investigate whether a documented, stable preset serialization format exists; otherwise keep native preset authoring out of the product.
5. Validate any candidate generated preset by opening it in FL Studio 20.7.2, checking every connector/link, saving, closing and reopening the project, and comparing the resulting graph.
6. Until this gate passes, use the logical manifest for preview/checklist and keep Patcher Setup Assistant as the supported fallback.

## Proposed standard graph

- From FL Studio Events -> each selected instrument's MIDI/Event input.
- Each selected instrument's Audio output -> To FL Studio Audio input.
- Multiple instrument returns are mixed by Patcher's host output path.
- Actual plugin connector names and availability must be checked per plugin.

## References

- Patcher manual: https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/plugins/Patcher.htm
- VFX Script manual: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/plugins/VFX%20Script.htm
- MIDI Scripting API: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/midi_scripting.htm
