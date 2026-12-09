# Office Phase 2 – integrated services and editor dashboard

The Office Command Centre is available as the ninth navigation page in the plugin editor.

## Connected controls

- **BOSS-1:** export an offline, deterministic multi-track Standard MIDI arrangement to the application data folder as `BOSS1-Office-Arrangement.mid`. This is starter MIDI composition material, not AI audio generation.
- **BOSS-2:** delegate a task to BOSS-1, BOSS-3 or Chamber Assistant; run an Office worker tick; view lifecycle and workload reports. Worker processing is triggered from the editor/message thread, never the audio callback.
- **BOSS-3:** add evidence claims with source and method, view the register, and save/load `evidence-register.json`. Evidence remains pending human review.
- **Chamber:** list the project root, read an allow-listed text file, or create a new allow-listed text file. Relative paths are confined, file payloads are capped at 1 MiB, and CREATE refuses to overwrite.

## Persistent data

Office runtime snapshot and evidence register are stored under the current user's application data directory in `MAD BOY PRAKASH/Office`. Chamber project files are rooted in that same Office directory.

The four services are available through `OfficeRuntime`; the editor dashboard calls these APIs on explicit button presses. No filesystem operation is performed from the audio callback.
