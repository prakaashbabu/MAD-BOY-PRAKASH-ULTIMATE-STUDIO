# Patcher Preset Automation – Research and Blueprint

## Verified Patcher capabilities

The official Patcher manual confirms that users can add plugin/effect/Control Surface modules from the Map context menu, activate connectors, create Event/Audio/Parameter links, and save or load Patcher presets through the wrapper preset menu. The manual also documents a VFX Script plugin that can transform incoming MIDI notes/automation and pass processed data to connected modules.

VFX Script is useful for MIDI processing inside an already-connected Patcher graph. It is not a documented API for creating Patcher modules or cables.

## Shared routing target

The initial four-instrument logical manifest is stored at:
PatcherTemplates/standard_instrument_rack.json

It gives Automatic Patcher Routing and the retained Setup Assistant one shared source of truth:
- each user-selected instrument is represented as an instrument slot;
- each slot requires an Event/MIDI input from the host input;
- each slot requires an Audio return to the host output;
- a static validator catches missing or broken logical links before a host operation.

This manifest is a logical blueprint only. It is not an Image-Line .fst file and cannot be imported into FL Studio. Connector labels are abstract; actual plugin connector names and availability must be checked per plugin.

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

## VFX Script role

VFX Script can be used inside a validated Patcher template for MIDI transformations such as note filtering or transposition. It does not solve the graph-construction problem. Any VFX Script code should be tested independently and must not be confused with Patcher Map automation.

## References

- Patcher manual: https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/plugins/Patcher.htm
- VFX Script manual: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/plugins/VFX%20Script.htm
- MIDI Scripting API: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/midi_scripting.htm
