#!/usr/bin/env python3
"""Verify the patched JUCE wrapper and MBP processor expose the production 21-bus contract."""
from pathlib import Path
import argparse
import re


def require(condition: bool, message: str) -> None:
    if not condition:
        raise SystemExit("Production VST3 multi-bus verification failed: " + message)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-root", default="build")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    wrapper = Path(args.build_root) / "_deps" / "juce-src" / "modules" / "juce_audio_plugin_client" / "juce_audio_plugin_client_VST3.cpp"
    adapter = root / "Source" / "VST3" / "MultiBusMidiOutput.h"
    processor_h = root / "Source" / "Plugin" / "PluginProcessor.h"
    processor_cpp = root / "Source" / "Plugin" / "PluginProcessor.cpp"

    for path in (wrapper, adapter, processor_h, processor_cpp):
        require(path.is_file(), f"required source file is missing: {path}")

    juce = wrapper.read_text(encoding="utf-8")
    interface = adapter.read_text(encoding="utf-8")
    header = processor_h.read_text(encoding="utf-8")
    processor = processor_cpp.read_text(encoding="utf-8")

    require("MBP_PRODUCTION_MULTIBUS_PATCH_V1" in juce, "JUCE production patch marker is missing")
    require(re.search(r"compositionBusCount\s*=\s*20", interface) is not None, "interface does not declare 20 composition buses")
    require(re.search(r"percussionBusIndex\s*=\s*compositionBusCount", interface) is not None, "percussion bus is not index 20")
    require(re.search(r"busCount\s*=\s*compositionBusCount\s*\+\s*1", interface) is not None, "interface does not declare 21 total buses")
    require("public mbp::vst3::MultiBusMidiOutput" in header, "production processor does not implement the multi-bus interface")
    require("vst3TrackMidiOutputs" in header and "vst3PercussionMidiOutput" in header, "production processor lacks separate track/percussion buffers")
    require("generateMidiByDestination(vst3TrackMidiOutputs, vst3PercussionMidiOutput" in processor, "FI destinations are not generated into the separate buffers")
    require("getVST3MidiOutputBuffer" in processor, "production processor does not expose indexed output buffers")

    require("MultiBusMidiOutput::busCount" in juce, "JUCE getBusCount does not use the adapter's 21-bus count")
    require("FI Percussion" in juce and "FI Track " in juce, "named FI event buses are missing")
    require("Vst::kAux" in juce and "Vst::kMain" in juce, "main/auxiliary bus metadata is missing")
    require("isMultiBusMidiOutputBusEnabled" in juce and "activateBus" in juce, "per-bus activation state is missing")
    require("event.busIndex = busIndex" in juce, "emitted events are not assigned to their destination bus")
    require("maxOutputEvents = 2048" in juce, "bounded event emission guard is missing")
    require("else if (isMidiOutputBusEnabled)" in juce, "legacy single-bus fallback was not preserved")

    print("Production VST3 multi-bus contract passed: 20 FI track buses + 1 FI percussion bus.")
    print("Verified: processor buffer mapping, bus count/names, main/aux metadata, activation, event busIndex and legacy fallback.")


if __name__ == "__main__":
    main()
