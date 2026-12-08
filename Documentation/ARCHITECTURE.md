# Architecture – Stage 1

## Dependency direction
Plugin shell -> Core services and module contracts -> feature modules.
Feature modules should depend on stable interfaces, not on the editor implementation.

## Module lifecycle
1. Register module before audio starts.
2. `initialise()` performs non-real-time setup.
3. `prepare()` receives the transition into playback readiness.
4. `process()` is the audio/MIDI processing boundary.
5. `release()` releases prepared resources.

Do not allocate memory, perform file I/O, or block in a module's real-time `process()` method.

## State
`ConfigService` stores serializable key/value configuration in a `ValueTree`.
`PluginState` serializes it into the host's plugin state blob.

## Stage boundary
The plugin shell and module system are established here. The internal synthesizer,
sample engine, live MIDI audition routing, composition modules and full interface
are later-stage work.
