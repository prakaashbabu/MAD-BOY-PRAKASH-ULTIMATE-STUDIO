# Automatic Patcher Setup – Product Requirement

## User workflow

The user chooses the FL Studio native instruments or compatible third-party VST instruments they want to use. MAD BOY PRAKASH should take responsibility for as much of the Patcher setup as can be achieved through a supported and safe integration. The user should not need to manually draw every MIDI or Audio cable.

## Priority order

1. **Automatic Patcher Routing (highest priority):** accept the user's instrument selection and build/apply a compatible routing arrangement with the least manual work possible.
2. **Patcher Setup Assistant (must be retained):** if direct automation is unavailable for a particular host/version/plugin, guide the user through the exact setup, show the routing map/checklist, identify missing links and help save a reusable preset.

These are complementary modes. The native Patcher Map graph itself remains ungenerated until Image-Line exposes a supported authoring interface or a seed `.fst` can be created and verified in FL Studio 20.7.2; the project deliberately does not guess the binary format.

## Supported FL Studio companion bridge

Image-Line's MIDI Scripting API can inspect selected Channel Rack channels and plugin names, rename channels, read/assign channel-to-Mixer Track routing, label Mixer Tracks, and create undo history points. The companion bridge can automate a useful part of host setup after the user selects instruments. It does not create Patcher Map modules or Event/Audio cables.

## Patcher graph automation proof gate

The public Patcher manual documents interactive module insertion, connector activation, Event/Audio/Parameter links, and saving/loading Patcher presets. It does not document a general external VST3 or MIDI Scripting API for constructing arbitrary Patcher graphs.

Do not use fragile blind mouse/keyboard automation as the only solution. Do not claim automatic graph creation until a real FL Studio 20.7.2 test confirms it.

## Shared version 2 routing blueprint

Automatic Patcher Routing and Patcher Setup Assistant share `PatcherTemplates/standard_instrument_rack.json`.

- Capacity: 1–16 instruments; four are represented in the default example.
- The user owns plugin selection; the manifest never silently chooses or replaces instruments.
- Each instrument has an Event input and an Audio return in a declared routing group.
- Patcher audio-return groups are separate from FL Studio Mixer Track assignments.
- Before apply: preview, explicit confirmation, project/routing snapshot, preserve unrelated state, and rollback on partial failure.
- The validator runs positive and negative structural tests.

Important: this is not a native .fst preset and cannot be loaded into Patcher. The Instrument Rack now contains a five-step Patcher Setup Assistant checklist with saved progress and a reset action. It is a user-confirmed guide only: it does not inspect the graph, create modules/cables, or verify live routing. See `Documentation/PATCHER_SETUP_ASSISTANT.md`. The Setup Assistant remains the fallback until a supported graph-authoring mechanism passes runtime validation.

## VFX Script

VFX Script can transform incoming MIDI notes/automation in an existing Patcher graph. It does not create Patcher modules or cables. See `Documentation/PATCHER_PRESET_AUTOMATION_RESEARCH.md`.
