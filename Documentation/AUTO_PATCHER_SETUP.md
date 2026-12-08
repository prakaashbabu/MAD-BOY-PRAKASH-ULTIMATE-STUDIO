# Automatic Patcher Setup – Product Requirement

## User workflow
The user chooses the FL Studio native instruments or compatible third-party VST instruments they want to use. MAD BOY PRAKASH should then take responsibility for as much of the Patcher setup as can be achieved through a supported and safe integration. The user should not need to manually draw every MIDI or Audio cable.

## Priority order
1. **Automatic Patcher Routing (highest priority):** accept the user's instrument selection and build/apply a compatible routing arrangement with the least manual work possible.
2. **Patcher Setup Assistant (must be retained):** if direct automation is unavailable for a particular host/version/plugin, guide the user through the exact setup, show the routing map/checklist, identify missing links and help save a reusable preset.

These are complementary modes. The assistant is not to be removed when automatic routing is developed.

## Desired automatic tasks
- Collect/confirm the instrument destinations selected by the user.
- Prepare MIDI Event links from the MAD BOY generator to the intended destinations.
- Prepare Audio return paths from each selected instrument to the appropriate Patcher/FL Studio mixer destination.
- Assign clear destination labels and channel/routing metadata.
- Detect unsupported or missing connectors and explain the limitation.
- Preview changes before applying them.
- Preserve existing project state, avoid replacing instruments or overwriting patches, and provide a safe recovery/undo path.
- Save and reload a reusable Patcher setup.

## Feasibility and integration layers

### Supported FL Studio companion bridge
Image-Line's MIDI Scripting API can inspect selected Channel Rack channels and plugin names, rename channels, read/assign channel-to-Mixer Track routing, label Mixer Tracks, and create undo history points. A one-time installed MAD BOY controller script can therefore automate a useful part of the host setup after the user selects instruments.

This bridge does not itself create Patcher Map modules or Event/Audio cables. It is a complementary host-control layer, not proof of full Patcher graph automation.

### Patcher graph automation proof gate
The Patcher manual documents interactive module insertion, connector activation, Event/Audio/Parameter links, and saving/loading Patcher presets. It does not document a general external VST3 or MIDI Scripting API for constructing arbitrary Patcher graphs.

Before claiming or implementing direct graph automation, investigate and prove one of these paths:
- An Image-Line-supported automation/integration mechanism.
- A companion setup utility that can safely create or apply the required Patcher setup with explicit user permission.
- A generated/importable Patcher preset/template, after its format and compatibility are validated in FL Studio 20.7.2.
- Another officially supported host workflow that achieves equivalent results.

Do not use fragile blind mouse/keyboard automation as the only solution. Do not claim automatic graph creation is implemented until a real FL Studio 20.7.2 test confirms it.

## Acceptance criteria
- User manually selects instruments; MAD BOY does not silently choose or replace them.
- Preferred path completes MIDI and Audio routing with minimal manual cable work.
- Supported companion bridge can safely inspect and route selected Channel Rack channels where applicable.
- Patcher graph automation is claimed only after a validated mechanism passes runtime tests.
- Fallback Setup Assistant remains accessible.
- Unsupported plugins/connectors are clearly reported rather than silently skipped.
- Existing project and instrument presets are preserved.
- Setup can be saved and reused.
- Runtime validation is completed in FL Studio 20.7.2 before release claims.

See `Documentation/FL_STUDIO_AUTOMATION_BRIDGE.md` for the supported companion bridge design and proof-of-concept tests.
