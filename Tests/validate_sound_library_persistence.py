#!/usr/bin/env python3
"""Static regression checks for Sound Library instrument save/restore lifecycle."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROCESSOR = (ROOT / "Source" / "Plugin" / "PluginProcessor.cpp").read_text(encoding="utf-8")
HEADER = (ROOT / "Source" / "Plugin" / "PluginProcessor.h").read_text(encoding="utf-8")


def function_body(signature: str) -> str:
    start = PROCESSOR.find(signature)
    if start < 0:
        raise AssertionError(f"function not found: {signature}")
    opening = PROCESSOR.find("{", start)
    depth = 0
    for index in range(opening, len(PROCESSOR)):
        if PROCESSOR[index] == "{":
            depth += 1
        elif PROCESSOR[index] == "}":
            depth -= 1
            if depth == 0:
                return PROCESSOR[opening + 1:index]
    raise AssertionError(f"unterminated function: {signature}")


save = function_body("void MadBoyPrakashAudioProcessor::getStateInformation")
restore = function_body("void MadBoyPrakashAudioProcessor::setStateInformation")
async_restore = function_body("void MadBoyPrakashAudioProcessor::handleAsyncUpdate")
load = function_body("bool MadBoyPrakashAudioProcessor::loadSoundLibraryInstrument")
stop = function_body("void MadBoyPrakashAudioProcessor::stopSoundLibraryPreview")

checks = {
    "processor uses JUCE AsyncUpdater for deferred restore": (
        "public juce::AsyncUpdater" in HEADER
        and "void handleAsyncUpdate() override;" in HEADER
    ),
    "loaded instrument path is protected by a critical section": (
        "juce::CriticalSection soundInstrumentStateLock;" in HEADER
        and "const juce::ScopedLock lock(soundInstrumentStateLock);" in save
        and "const juce::ScopedLock lock(soundInstrumentStateLock);" in load
    ),
    "host state serializes the loaded instrument path": (
        'config.setString("library.instrument.file", instrumentPath);' in save
        and save.find("config.setString") < save.find("state.saveTo")
    ),
    "host restore queues the saved path only after valid state load": (
        "if (!state.loadFrom(data, sizeInBytes, config))" in PROCESSOR
        and 'pendingSoundInstrumentPath = config.getString("library.instrument.file");' in restore
        and "hasPendingSoundInstrumentRestore = true;" in restore
        and "triggerAsyncUpdate();" in restore
    ),
    "host callback does not synchronously decode the saved instrument": (
        "loadSoundLibraryInstrument(" not in restore
        and restore.find("triggerAsyncUpdate();") > restore.find("hasPendingSoundInstrumentRestore = true;")
    ),
    "deferred handler consumes pending restore exactly once": (
        "if (!hasPendingSoundInstrumentRestore)" in async_restore
        and "pendingSoundInstrumentPath.clear();" in async_restore
        and "hasPendingSoundInstrumentRestore = false;" in async_restore
    ),
    "deferred handler restores instrument through normal loader": (
        "loadSoundLibraryInstrument(file, report)" in async_restore
        and "file.existsAsFile()" in async_restore
    ),
    "missing or invalid saved instrument clears active instrument safely": (
        "stopSoundLibraryPreview();" in async_restore
        and "Saved Sound Library instrument could not be restored:" in async_restore
    ),
    "successful manual load invalidates stale queued host restore only after decoding": (
        "cancelPendingUpdate();" in load
        and load.find("cancelPendingUpdate();") > load.find("reader->read(&destination.samples")
        and "pendingSoundInstrumentPath.clear();" in load
        and "hasPendingSoundInstrumentRestore = false;" in load
        and load.find("cancelPendingUpdate();") < load.find("soundInstrumentRegions[index] = std::move(stagedRegions[index]);")
    ),
    "instrument load never mutates the audition preview slot during staging": (
        "loadSoundLibraryPreview(" not in load
        and "decode into the staging bank without" in load
    ),
    "successful instrument-bank replacement invalidates voices from the old bank": (
        "previewGeneration.fetch_add(1, std::memory_order_acq_rel);" in load
        and load.find("soundInstrumentRegionCount.store") < load.find("previewGeneration.fetch_add")
        and load.find("previewGeneration.fetch_add") < load.find("soundLibraryInstrumentMode.store(true")
    ),
    "failed region decode preserves the prior active mode and preview slot": (
        "soundLibraryInstrumentMode.store(previousMode, std::memory_order_release);" in load
        and "activePreviewSlot.store" not in load
        and "previewGeneration.fetch_add" in load
    ),
    "successful load records the source path for next save": (
        "loadedSoundInstrumentPath = file.getFullPathName();" in load
        and "soundLibraryInstrumentMode.store(true" in load
    ),
    "stopping instrument clears persisted source path": (
        "loadedSoundInstrumentPath.clear();" in stop
        and "soundLibraryInstrumentMode.store(false" in stop
    ),
    "destructor cancels queued async restore": (
        "cancelPendingUpdate();" in function_body("MadBoyPrakashAudioProcessor::~MadBoyPrakashAudioProcessor")
    ),
}
for name, passed in checks.items():
    print(("PASS" if passed else "FAIL") + ": " + name)
failed = [name for name, passed in checks.items() if not passed]
if failed:
    raise SystemExit("Sound Library persistence validation failed: " + "; ".join(failed))
print("Sound Library persistence validation passed.")
