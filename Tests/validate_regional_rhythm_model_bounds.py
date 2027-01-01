from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "Source/Office/Future/RegionalRhythmIntelligence.cpp").read_text(encoding="utf-8")

checks = {
    "tabla manifest sample count is bounded": "rows->size() > 4096" in SOURCE,
    "tabla model labels are bounded": "grouped.size() >= 128" in SOURCE and "rows->size() > 128" in SOURCE,
    "model loader rejects duplicate labels and invalid counts": (
        "next.find(label) != next.end()" in SOURCE and "sampleCount < 1" in SOURCE
    ),
    "model loader validates finite normalized descriptors": (
        "Out-of-range or non-finite model feature." in SOURCE
    ),
    "tala import bounds corpus and rejects duplicate names": (
        "rows->size() > 128" in SOURCE and "compareIgnoreCase(ref.name)" in SOURCE
    ),
    "tala matching validates finite normalized input": (
        "invalid accent profile: values must be finite and normalized to 0..1" in SOURCE
    ),
}
for name, passed in checks.items():
    print(("PASS" if passed else "FAIL") + ": " + name)
if not all(checks.values()):
    raise SystemExit("PRO VIDYA regional model validation failed")
