from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EDITOR = (ROOT / "Source/Plugin/PluginEditor.cpp").read_text(encoding="utf-8")

checks = {
    "rhythm page exposes its four live layer controls instead of overlaying FI workspace": (
        EDITOR.count("const bool showPreview = isPatcherAssistantPage || current == 2;") == 2
        and "current == 1 || current == 4 || current == 7" in EDITOR
        and "current == 1 || current == 2 || current == 4 || current == 7" not in EDITOR
    ),
    "rhythm controls map to the four FI pad layers": (
        "static_cast<mbp::fi::FITrackOffice::PadLayer>(i)" in EDITOR
    ),
    "rhythm velocity slider converts percentage to MIDI velocity": (
        "static_cast<int>(std::lround(value * 1.27))" in EDITOR
    ),
    "rhythm layer edit skips locked pads": (
        "pad.layer != layer || pad.locked" in EDITOR
    ),
    "rhythm layer edit persists through FI office and updates realtime engine": (
        "office.setPercussionPad(padIndex, pad)" in EDITOR
        and "realtime.setPad(padIndex, pad.enabled, false, pad.locked" in EDITOR
    ),
    "rhythm controls initialize from actual pad velocities": (
        "void refreshPercussionLayers()" in EDITOR
        and "velocitySums[layerIndex] += pad.velocity;" in EDITOR
        and "if (current == 2)\n            refreshPercussionLayers();" in EDITOR
    ),
}

failed = [name for name, passed in checks.items() if not passed]
for name, passed in checks.items():
    print(("PASS" if passed else "FAIL") + ": " + name)
if failed:
    raise SystemExit("FI rhythm control wiring regression(s): " + ", ".join(failed))
