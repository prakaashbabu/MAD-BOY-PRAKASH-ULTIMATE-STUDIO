# MAD BOY PRAKASH — Native Patcher 20-Port Rack

## Correct routing model

The FI rack has 20 independent MIDI/event destinations. Do **not** split one incoming keyboard stream by pitch range: that would make a note belong to one slot based on its pitch and would not preserve 20 independently authored FI tracks.

Use FL Studio's native Patcher Event ports instead:

- FI destination 01 → MIDI port 1 → Patcher Event output Port 1 → Instrument 01.
- Continue one-to-one through FI destination 20 → MIDI port 20 → Patcher Event output Port 20 → Instrument 20.
- Each instrument's audio output returns to the Patcher **To FL Studio** node; the rack sums these returns.

This preserves note-on/note-off, velocity, timing, overlapping notes and pitch independently for each port. MIDI channels within a port remain available to the receiving instrument; the 20 destinations are ports, not 20 MIDI channels.

## Build the graph in FL Studio

1. Back up the project. Create or open the Mixer insert that will host the rack.
2. Add **Patcher** to that Mixer insert.
3. On the Patcher Map, use the **From FL Studio** node. Right-click it and activate **Patcher → Outputs → Events → Port 1**. Repeat for Ports 2–20.
4. Add the 20 user-selected generator/instrument plugins. Do not replace existing instruments or presets.
5. Connect Event Port 1 to Instrument 01's Event input, Port 2 to Instrument 02, continuing one-to-one through Port 20.
6. Connect each instrument's Audio output to **To FL Studio**. Confirm all 20 audio returns are present and summed.
7. Create 20 FL Studio MIDI Out channels (or the project's equivalent 20 independent MIDI sources) and set their output ports to 1–20 respectively. Never assign two FI destinations to the same port.
8. Save the Patcher preset using the wrapper's **Save preset as** command. Reopen it in a fresh project and verify all nodes and cables persist.

## Machine-readable specification

`standard_instrument_rack.json` is format version 4. It declares 20 unique Event ports and direct cables, plus 20 summed audio returns. Run:

```powershell
python Tests/validate_patcher_manifest.py
```

The validator checks unique port ownership, direct host-to-instrument links, complete audio returns and negative cases (duplicate/missing ports, missing cables, 16-port truncation, and accidental reintroduction of the pitch splitter).

## Important validation boundary

The JSON is a logical graph specification, **not** a native FL Studio `.fst` preset. The repository deliberately does not fabricate undocumented binary preset serialization. The actual Patcher modules, activated ports, cables, save/reopen and live event/audio routing still require a runtime acceptance test in FL Studio. CI validates the specification only; it cannot claim those host operations passed.

## Official Image-Line references

- VFX Script: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/plugins/VFX%20Script.htm
- Patcher: https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/plugins/Patcher.htm
- MIDI Scripting: https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/midi_scripting.htm
