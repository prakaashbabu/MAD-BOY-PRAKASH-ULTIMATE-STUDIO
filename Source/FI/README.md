# FI Office

FI is the track execution and delivery layer for MAD BOY PRAKASH Ultimate Studio.

## V1 scope
- Maximum 20 active tracks, including one dedicated percussion track at track ID 0.
- Dedicated percussion track has 40 independently configurable pads, grouped as LOW, MID, HIGH and FX.
- Per-track mute, solo, lock, MIDI channel, instrument label, volume and pan metadata.
- Track duplicate/replace, bounded 32-version history and undo.
- Re-create and re-generate requests are delegated to BOSS-1 only through BOSS-2. BOSS-2 remains the sole decision maker and reviewer.
- FI applies a returned note plan only when the correlated BOSS-1 task has been approved by BOSS-2. Invalid or unapproved data cannot replace the existing notes.
- FI state is serialized into the plugin's normal state payload.
- Vocal/Main Melody is the default reference. A user may select an external .mid/.midi file; FI records the path and falls back to Vocal/Main Melody if the file is missing.

## Current implementation boundary
The FI data model, approval gate, state serialization and workspace controls are integrated. The current BOSS-1 worker still returns a deterministic composition brief rather than generated MIDI. Therefore a real generated note sequence must be supplied to applyApprovedResult after BOSS-2 approval. External MIDI path selection is implemented, but parsing, note extraction and automatic alignment are not yet implemented. The current workspace exposes pad enable/disable and track operations; detailed pad velocity/layer editing, full piano-roll editing, and automatic FL Studio/Patcher routing are not yet implemented. Do not treat the FI module as a finished autonomous MIDI generator.
