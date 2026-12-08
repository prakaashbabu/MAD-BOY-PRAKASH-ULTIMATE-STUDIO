# LOW CPU Mode and FL Studio Performance Guide

## What the in-plugin switch does today

The Preferences workspace includes a persistent **LOW CPU MODE** switch. Its current implemented effect is deliberately narrow: it suppresses the StudioPage panel's decorative glow treatment. The preference is stored in the plugin's existing ConfigService state and restored with the plugin state.

The switch does **not** change sample rate, audio buffer size, FL Studio thread scheduling, Patcher routing, or the processing behavior of external instruments. It does not automatically suspend, unload, or sleep third-party plugins. Those operations are controlled by the host and the instrument/plugin wrappers.

This is an honest first step rather than a false promise of a global CPU limiter. The plugin's present MIDI generator is lightweight and sample-clocked; preserving its event timing is more important than skipping MIDI work in a low-CPU profile.

## Practical Patcher workflow

1. Open the Patcher Map and enable its **Performance** display.
2. Inspect the CPU value shown for each module and the Patcher total. Image-Line documents this view as a way to identify resource-intensive modules.
3. Keep only the instruments needed for the current arrangement connected and active. Remove duplicate or unused instrument instances from the active patch when they are not needed.
4. Use Patcher's **Multithread plugins on this map** option only after checking that the plugins behave correctly with threaded processing.
5. Route demanding instruments to independent Mixer Tracks where practical. Avoid unnecessary serial effect chains and duplicate heavy instruments.
6. Save a separate Patcher preset for a lighter performance setup if a project needs a reduced arrangement.

Patcher's CPU readout is the useful place to identify which instrument or effect is actually consuming processing time. A single global switch in this MIDI generator cannot accurately decide which external instrument is safe to suspend.

## FL Studio settings to review

- In **Options > Audio Settings**, review multithreaded generator processing and multithreaded mixer processing.
- Smart Disable can reduce load for inactive plugins when enabled in both the global audio settings and individual plugin wrappers. Test it carefully: Image-Line warns that time-based, envelope-based, and long-decay effects may behave unexpectedly.
- Close unused plugin windows and avoid running unnecessary plugin instances.
- On Windows/Intel/AMD systems, Image-Line's optimization guide recommends avoiding extremely short buffers; its general guidance is approximately 10–40 ms, adjusted for the project and interface.
- Use a sensible sample rate such as 44.1 kHz or 48 kHz unless the project specifically requires a higher rate.
- If audio glitches appear, identify the busiest plugin and test it in isolation before changing many settings at once.

## Planned safeguards (not yet implemented)

- Patcher-aware destination routing and per-destination event filtering.
- Host-visible CPU/load warning, if a reliable host metric is available.
- Optional user-controlled routing profiles for light, balanced, and full arrangements.
- A compatibility-tested workflow for unused destination management.

Automatic external instrument sleep and automatic Patcher graph changes are not claimed until a supported host API or a verified user-controlled workflow exists.

## Official references

- Patcher manual: https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/plugins/Patcher.htm
- FL Studio performance optimization: https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/app_opt.htm
- Audio settings: https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/envsettings_audio.htm
