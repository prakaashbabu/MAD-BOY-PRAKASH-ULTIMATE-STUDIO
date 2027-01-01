#!/usr/bin/env python3
"""Static integration checks for the FI workspace's MIDI controls and dashboard visibility."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WORKSPACE = (ROOT / "Source" / "FI" / "FIWorkspaceComponent.cpp").read_text(encoding="utf-8")
HEADER = (ROOT / "Source" / "FI" / "FIWorkspaceComponent.h").read_text(encoding="utf-8")
TRACK_OFFICE = (ROOT / "Source" / "FI" / "FITrackOffice.cpp").read_text(encoding="utf-8")
UNIT_TESTS = (ROOT / "Tests" / "FITrackOfficeTests.cpp").read_text(encoding="utf-8")

checks = {
    "batch import control is declared in the FI workspace": 'importAllExternalMidi { "IMPORT ALL MIDI TRACKS" }' in HEADER,
    "batch import button calls the atomic FI multi-track importer": (
        "importAllExternalMidi.onClick" in WORKSPACE
        and "fi.importExternalMidiTracks(importedIds, report)" in WORKSPACE
    ),
    "batch import button is placed in the composition action row": (
        "importAllExternalMidi.setBounds(actions.removeFromLeft(150)" in WORKSPACE
    ),
    "batch import is enabled only for a valid external MIDI source with free capacity": (
        "importAllExternalMidi.setEnabled(fi.referenceMode() == FITrackOffice::ReferenceMode::ExternalMidi" in WORKSPACE
        and "fi.externalMidiTrackCount() > 0" in WORKSPACE
        and "fi.activeTrackCount() < fi.availableCompositionTrackCapacity()" in WORKSPACE
    ),
    "batch import control is hidden with the composition workspace in dashboard mode": (
        "juce::Component* compositionComponents[]" in WORKSPACE
        and "&importAllExternalMidi" in WORKSPACE.split("juce::Component* compositionComponents[]", 1)[1].split("};", 1)[0]
    ),
    "dashboard toggle reapplies visibility before layout and refresh": (
        "setDashboardVisibility();\n        resized();\n        refresh();" in WORKSPACE
    ),
    "multi-track export uses the FI all-track MIDI writer": "exportAllTracksMidiFile(destination)" in WORKSPACE,
    "atomic import regression coverage remains present": (
        "Batch MIDI import maps every note-bearing source track to its own FI slot atomically" in UNIT_TESTS
        and "Batch MIDI import splits mixed-channel source tracks into separate FI slots" in UNIT_TESTS
    ),
    "FI multi-track import retains rollback behavior": (
        "Batch import was rolled back" in TRACK_OFFICE
        and "restore every section, history stack and slot" in TRACK_OFFICE
    ),
}
failed = [name for name, passed in checks.items() if not passed]
for name, passed in checks.items():
    print(("PASS" if passed else "FAIL") + ": " + name)
if failed:
    raise SystemExit("FI workspace UI integration checks failed: " + "; ".join(failed))
print("FI workspace UI integration validation passed.")
