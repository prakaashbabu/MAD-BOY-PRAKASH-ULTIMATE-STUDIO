#!/usr/bin/env python3
"""Static integration check for Sound Library SFZ instrument selection."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EDITOR = (ROOT / "Source" / "Plugin" / "PluginEditor.cpp").read_text(encoding="utf-8")
PROCESSOR = (ROOT / "Source" / "Plugin" / "PluginProcessor.cpp").read_text(encoding="utf-8")
SFZ = (ROOT / "Source" / "Resources" / "SfzPreset.h").read_text(encoding="utf-8")
UNIT_TESTS = (ROOT / "Tests" / "SoundLibraryFileTypesTests.cpp").read_text(encoding="utf-8")

checks = {
    "Sound Library instrument chooser offers SFZ": '*.ogg;*.sfz' in EDITOR,
    "instrument chooser describes audio and SFZ formats": "Choose an audio sample or SFZ preset" in EDITOR,
    "instrument action has a format-neutral default label": 'setButtonText("LOAD INSTRUMENT")' in EDITOR,
    "selected SFZ preset receives a dedicated load action": 'setButtonText("LOAD SFZ INSTRUMENT")' in EDITOR,
    "selected audio sample receives its own load action": 'setButtonText("LOAD SAMPLE INSTRUMENT")' in EDITOR,
    "selection status distinguishes SFZ, audio, MIDI and catalog-only presets": all(
        marker in EDITOR for marker in (
            "SFZ PRESET SELECTED", "AUDIO SAMPLE SELECTED", "MIDI FILE SELECTED",
            "PRESET CATALOG ENTRY"
        )
    ),
    "previewing a non-audio file stops any previous preview": (
        'audioProcessor.stopSoundLibraryPreview();' in EDITOR
        and "it cannot be auditioned with PREVIEW AUDIO" in EDITOR
    ),
    "indexed SFZ selection bypasses the audio-only guard": (
        'const bool isSfzPreset = file.getFileExtension().equalsIgnoreCase(".sfz");' in EDITOR
        and 'if (!isAudioSampleFile(file) && !isSfzPreset)' in EDITOR
    ),
    "unsupported-format message distinguishes SFZ from catalog-only formats": (
        "bounded multi-region SFZ presets" in EDITOR
        and "SF2 and host presets remain catalogued only" in EDITOR
    ),
    "instrument loader parses multi-region SFZ presets": "parseSfzPreset(file, preset, report)" in PROCESSOR,
    "SFZ parser enforces bounded region capacity": "maximumRegions = 32" in SFZ,
    "SFZ key alias sets low, high and root key together": (
        'key == "key" || key == "lokey"' in SFZ
        and "region.lowKey = note;" in SFZ
        and "region.highKey = note;" in SFZ
        and "region.rootKey = note;" in SFZ
        and "SFZ key alias sets low, high and root key with scope inheritance" in UNIT_TESTS
    ),
    "SFZ parser rejects unterminated quoted values and block comments": (
        "hasWellFormedSfzLexicalStructure" in SFZ
        and "unterminated quoted value or block comment" in SFZ
        and "SFZ parser rejects both unterminated quoted values and block comments" in UNIT_TESTS
    ),
    "SFZ group defaults are inherited by regions with local overrides": (
        'if (token == "<group>")' in SFZ
        and "parsed.regions.push_back(groupDefaults);" in SFZ
        and "Group opcodes are inherited" in SFZ
        and "SFZ group opcodes are inherited and region opcodes override them" in UNIT_TESTS
    ),
    "SFZ control fixture uses C++ escaped quotes and newline delimiters": (
        'default_path=\\\"sfz-samples/\\\"\\n' not in UNIT_TESTS
        and 'default_path=\\\"sfz-samples/\\\"\\\\n' not in UNIT_TESTS
    ),
    "SFZ control default_path resolves quoted relative sample paths": (
        'if (token == "<control>")' in SFZ
        and 'key == "default_path"' in SFZ
        and "sampleBaseDirectory" in SFZ
        and ".getChildFile(juce::String::fromUTF8(value.c_str()))" in SFZ
        and "SFZ control default_path resolves quoted relative sample folders" in UNIT_TESTS
    ),
    "SFZ global defaults flow through group and region scopes": (
        'if (token == "<global>")' in SFZ
        and "globalDefaults = SfzRegion {};" in SFZ
        and "groupDefaults = globalDefaults;" in SFZ
        and "SFZ global opcodes flow through groups and regions" in UNIT_TESTS
    ),
    "SFZ parser rejects malformed bare tokens and empty opcode values": (
        "malformed opcode token" in SFZ
        and "opcode names and values must not be empty" in SFZ
        and "SFZ parser rejects malformed and empty opcode values" in UNIT_TESTS
    ),
    "SFZ parser supports bounded sample offsets and continuous loop playback": (
        all(opcode in SFZ for opcode in ("offset", "loop_mode", "loop_start", "loop_end"))
        and "destination.sampleStart" in PROCESSOR
        and "destination.sampleEnd" in PROCESSOR
        and "voice.loopContinuous" in PROCESSOR
        and "playbackBoundary" in PROCESSOR
        and "SFZ sample offsets, end points and continuous loops inherit and override" in UNIT_TESTS
    ),
    "SFZ one-shot mode ignores note-off and plays through sample end": (
        'value == "one_shot"' in SFZ
        and "region.oneShot = true" in SFZ
        and "destination.oneShot = definition.oneShot" in PROCESSOR
        and "target->oneShot = source.oneShot" in PROCESSOR
        and "if (!voice.oneShot)" in PROCESSOR
        and "loop_mode=one_shot" in UNIT_TESTS
        and "loop_mode=loop_sustain" in UNIT_TESTS
        and "destination.loopSustain = definition.loopSustain" in PROCESSOR
        and "voice.loopSustain = source.loopSustain" in PROCESSOR
        and "if (voice.loopSustain)" in PROCESSOR
    ),
    "SFZ parser supports bounded ADSR envelope opcodes and inheritance": (
        all(opcode in SFZ for opcode in ("ampeg_delay", "ampeg_attack", "ampeg_hold", "ampeg_decay", "ampeg_sustain", "ampeg_release"))
        and "destination.delaySeconds" in PROCESSOR
        and "destination.attackSeconds" in PROCESSOR
        and "destination.holdSeconds" in PROCESSOR
        and "voice.delaySamplesRemaining" in PROCESSOR
        and "voice.holdSamplesRemaining" in PROCESSOR
        and "SFZ delay and hold envelope opcodes inherit and override with bounded values" in UNIT_TESTS
        and "SFZ delay and hold select the correct initial envelope stage" in UNIT_TESTS
        and "destination.decaySeconds" in PROCESSOR
        and "destination.sustainLevel" in PROCESSOR
        and "destination.releaseSeconds" in PROCESSOR
        and "SFZ ADSR opcodes inherit through global/group scopes and override per region" in UNIT_TESTS
    ),
    "SFZ amp_keytrack inherits and affects per-note playback gain": (
        'key == "amp_keycenter"' in SFZ
        and 'key == "amp_keytrack"' in SFZ
        and "destination.amplitudeKeyTrackDb = juce::jlimit" in PROCESSOR
        and "amplitudeKeyTrackGain(" in PROCESSOR
        and "SFZ amp_keytrack inherits and applies per-key gain" in UNIT_TESTS
    ),
    "SFZ pitch_keytrack inherits and changes per-note playback transposition": (
        'key == "pitch_keytrack"' in SFZ
        and "destination.pitchKeyTrack = juce::jlimit" in PROCESSOR
        and "samplePitchRatio(target->midiNote, source.rootKey, source.pitchKeyTrack)" in PROCESSOR
        and "samplePitchRatio(int midiNote, int rootNote, float centsPerKey" in (ROOT / "Source" / "Resources" / "SoundLibraryFileTypes.h").read_text(encoding="utf-8")
        and "SFZ pitch_keytrack inherits, overrides and scales sample transposition" in UNIT_TESTS
    ),
    "SFZ amp_velcurve_N inherits and shapes actual per-voice playback gain": (
        'key.rfind("amp_velcurve_", 0) == 0' in SFZ
        and "destination.amplitudeVelocityCurve = definition.amplitudeVelocityCurve" in PROCESSOR
        and "velocityCurveGain(voice.velocity, source.amplitudeVelocityCurve)" in PROCESSOR
        and "SFZ amp_velcurve_N inherits and interpolates velocity gain" in UNIT_TESTS
        and "velocityCurveGain(float velocity, const SfzAmplitudeVelocityCurve& curve)" in (ROOT / "Source" / "Resources" / "SoundLibraryFileTypes.h").read_text(encoding="utf-8")
    ),
    "SFZ amp_veltrack inherits and scales per-voice MIDI velocity": (
        'key == "amp_veltrack"' in SFZ
        and "destination.velocityTrack = definition.velocityTrack" in PROCESSOR
        and "velocityTrackGain(voice.velocity, source.velocityTrack)" in PROCESSOR
        and "SFZ amp_veltrack inherits and scales velocity response" in UNIT_TESTS
    ),
    "SFZ pitch_veltrack inherits and changes per-note playback pitch": (
        'key == "pitch_veltrack"' in SFZ
        and "destination.pitchVelocityTrackCents" in PROCESSOR
        and "pitchVelocityRatio(target->velocity, source.pitchVelocityTrackCents)" in PROCESSOR
        and "pitchVelocityRatio(float velocity, float centsAcrossRange)" in (ROOT / "Source" / "Resources" / "SoundLibraryFileTypes.h").read_text(encoding="utf-8")
        and "SFZ pitch_veltrack inherits, overrides and maps velocity to pitch" in UNIT_TESTS
    ),
    "SFZ transpose inherits and changes actual playback pitch": (
        'key == "transpose"' in SFZ
        and "destination.transposeSemitones" in PROCESSOR
        and "source.transposeSemitones" in PROCESSOR
        and "SFZ transpose inherits, overrides and changes playback pitch in semitones" in UNIT_TESTS
    ),
    "SFZ parser supports bounded pan and fine-tune opcodes": (
        'key == "volume" || key == "pan" || key == "tune"' in SFZ
        and 'number < minimum || number > maximum' in SFZ
        and "destination.pan" in PROCESSOR
        and "destination.tuneCents" in PROCESSOR
        and "source.pan" in PROCESSOR
        and "source.tuneCents" in PROCESSOR
        and "SFZ pan and tune opcodes reject out-of-range and non-finite values" in UNIT_TESTS
    ),
    "SFZ zero-duration attack and decay begin at the configured sustain level": (
        "initialEnvelopeLevel" in (ROOT / "Source" / "Resources" / "SoundLibraryFileTypes.h").read_text(encoding="utf-8")
        and "initialEnvelopeLevel(voiceAttack, voiceDecay, target->sustainLevel)" in PROCESSOR
        and "voice.attackSamplesRemaining == 0 && voice.decaySamplesTotal == 0" in PROCESSOR
        and "SFZ zero-duration ADSR starts at the correct envelope level" in UNIT_TESTS
    ),
    "stereo SFZ samples retain their stereo image and use balance pan": (
        "sourceChannels == 1" in PROCESSOR
        and "interpolateChannel(0) * gainBase * panGains.left" in PROCESSOR
        and "interpolateChannel(1) * gainBase * panGains.right" in PROCESSOR
        and "stereoBalanceGains(float pan)" in (ROOT / "Source" / "Resources" / "SoundLibraryFileTypes.h").read_text(encoding="utf-8")
        and "SFZ stereo pan preserves centre image and attenuates opposite side" in UNIT_TESTS
    ),
    "SFZ sample playback applies equal-power stereo pan and cents tuning": (
        "const float leftGain = std::cos(angle);" in PROCESSOR
        and "const float rightGain = std::sin(angle);" in PROCESSOR
        and "static_cast<double>(source.tuneCents) / 1200.0" in PROCESSOR
    ),
    "SFZ parser supports bounded velocity-zone opcodes": (
        'key == "lovel" || key == "hivel"' in SFZ
        and "region.lowVelocity > region.highVelocity" in SFZ
    ),
    "MIDI velocity selects the matching SFZ region": (
        "velocity >= candidate.lowVelocity && velocity <= candidate.highVelocity" in PROCESSOR
        and "definition.lowVelocity" in PROCESSOR
        and "definition.highVelocity" in PROCESSOR
    ),
    "unit tests cover independent multi-region key zones": (
        "SFZ multi-region presets preserve independent samples, ranges and roots" in UNIT_TESTS
        and "SFZ parser accepts the complete 32-region bank capacity" in UNIT_TESTS
    ),
}
failed = [name for name, passed in checks.items() if not passed]
for name, passed in checks.items():
    print(("PASS" if passed else "FAIL") + ": " + name)
if failed:
    raise SystemExit("Sound Library SFZ UI integration checks failed: " + "; ".join(failed))
print("Sound Library SFZ UI integration validation passed.")
