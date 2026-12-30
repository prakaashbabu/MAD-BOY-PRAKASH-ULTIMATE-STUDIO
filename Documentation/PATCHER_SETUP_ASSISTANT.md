# Patcher Setup Assistant

The Instrument Rack workspace includes a five-step Patcher setup checklist.

## Checklist

1. Open FL Studio Patcher and keep the user's existing instruments and presets.
2. Connect MAD BOY PRAKASH MIDI/Event output to each chosen instrument's Event input.
3. Connect each instrument's Audio output to the intended Patcher audio output path.
4. Check MIDI channel filters and confirm that each instrument receives the intended notes.
5. Save the Patcher preset, close/reopen it, and verify that the routing is retained.

## Progress behaviour

- Each checklist item can be checked independently.
- Progress is stored in ConfigService and included in the plugin state, so it is retained when the host saves/restores the plugin state.
- Reset Checklist clears the five progress flags.
- The checklist records the user's confirmation only. It does not inspect Patcher's graph, create modules, connect cables, or validate live audio/MIDI flow.

## Automation boundary

Automatic Patcher graph authoring remains the higher-priority development goal. The checklist is the companion fallback while a supported and version-tested graph-authoring mechanism is unavailable. The existing FL Studio MIDI Controller Script bridge can assist with Channel Rack-to-Mixer routing, but it is not a Patcher graph editor.

Do not interpret a checked item as host-verified. The user must confirm the corresponding connection in FL Studio.
