# Logical Patcher Rack Generator

The generator expands the MAD BOY logical rack plan from 1 to 16 instrument slots and emits a JSON routing manifest with one logical Event input and one summed Audio return per slot, plus an optional Graphviz DOT diagram.

## Examples

Generate the default eight-slot plan:

    python scripts/patcher_manifest_generator.py --count 8 --output build/patcher-rack-8.json --dot build/patcher-rack-8.dot

Generate all sixteen slots with explicit names:

    python scripts/patcher_manifest_generator.py --count 16 --names "Bass,Pluck,Lead,Pad,Drums,Piano,Strings,Vocal,Flute,Sitar,Drone,FX,Tabla,Dholak,Choir,Texture" --output build/patcher-rack-16.json --dot build/patcher-rack-16.dot

Open the DOT file with Graphviz to render a visual plan. Names are labels and logical track IDs only; the generator does not load plugins.

## Important boundary

This is a logical routing-plan generator, not a native FL Studio Patcher Map generator. It does not create .fst files, invent connector IDs, or write plugin state. FL Studio's nested Patcher serialization has not yet been established from a verified FL Studio 20.7.2 sample and host round-trip. The existing read-only FST inspector remains the only supported .fst operation.

The output is suitable for review, validation, and future host-adapter input. It must not be imported into FL Studio as a native preset.
