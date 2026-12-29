#!/usr/bin/env python3
"""Static validation for the optional FL Studio MIDI controller script."""
import ast
from pathlib import Path

root = Path(__file__).resolve().parents[1]
script_path = root / "FLStudio" / "MAD_BOY_PRAKASH" / "device_MadBoyPrakash.py"
source = script_path.read_text(encoding="utf-8")
tree = ast.parse(source, filename=str(script_path))
functions = {node.name for node in tree.body if isinstance(node, ast.FunctionDef)}
required = {"OnInit", "OnDeInit", "OnControlChange", "preview_routing", "apply_preview",
            "_same_preview", "_build_preview", "_plugin_name"}
missing = required - functions
if missing:
    raise SystemExit("Missing functions: " + ", ".join(sorted(missing)))
forbidden = {"eval", "exec", "compile", "__import__"}
for node in ast.walk(tree):
    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id in forbidden:
        raise SystemExit("Forbidden dynamic execution call: " + node.func.id)
calls = {node.func.attr for node in ast.walk(tree) if isinstance(node, ast.Call) and isinstance(node.func, ast.Attribute)}
for name in ("selectedChannel", "getChannelType", "getChannelName", "getTargetFxTrack",
             "getPluginName", "trackNumber", "safeToEdit", "saveUndo", "setTargetFxTrack"):
    if name not in calls:
        raise SystemExit("Missing expected FL API call: " + name)
for required_guard in (
    'hasattr(channels, "setTargetFxTrack")',
    'hasattr(general, "safeToEdit")',
    'channels.getChannelType(index) != item["channel_type"]',
    'channels.getChannelName(index) != item["name"]',
    '_plugin_name(index) != item["plugin"]',
    'actual_track != item["to_track"]',
    'channels.getTargetFxTrack(item["index"]) != item["from_track"]',
):
    if required_guard not in source:
        raise SystemExit("Missing safety/revalidation check: " + required_guard)
if "does not create independent MIDI output buses or Patcher Map cables" not in source:
    raise SystemExit("MIDI bus and native Patcher graph limitations must remain explicit")
if "MAX_INSTRUMENT_DESTINATIONS = 20" not in source:
    raise SystemExit("The bridge must retain the 20-instrument batch limit")
doc = (root / "FLStudio" / "MAD_BOY_PRAKASH" / "README.md").read_text(encoding="utf-8")
if "inspection-only mode" not in doc:
    raise SystemExit("Old-host inspection-only limitation must be documented")
vfx_path = root / "PatcherTemplates" / "MBP_20_Zone_Event_Router.py"
vfx_source = vfx_path.read_text(encoding="utf-8")
vfx_tree = ast.parse(vfx_source, filename=str(vfx_path))
vfx_functions = {node.name for node in vfx_tree.body if isinstance(node, ast.FunctionDef)}
if not {"onTriggerVoice", "onReleaseVoice", "onTick", "createDialog", "_output_for_note"}.issubset(vfx_functions):
    raise SystemExit("VFX router is missing required callbacks")
if ("SLOT_COUNT = 20" not in vfx_source
        or "for slot in range(SLOT_COUNT)" not in vfx_source
        or "voice.output = output_index" not in vfx_source):
    raise SystemExit("VFX router must expose all 20 indexed Event outputs")
print("FL Studio bridge and 20-zone VFX source static validation passed.")


# Exercise the controller callbacks against a deterministic mock of FL Studio's
# embedded modules. This validates preview/apply safety and rollback behavior;
# it does not replace a runtime test inside the actual FL Studio host.
import contextlib
import importlib.util
import io
import sys
import types


def run_mock_runtime_tests():
    state = {
        "selected": [0, 1, 2],
        "channels": {
            0: {"name": "Bass", "type": 1, "plugin": "FLEX", "track": 4},
            1: {"name": "Keys", "type": 2, "plugin": "Sytrus", "track": 5},
            2: {"name": "Automation", "type": 9, "plugin": "Automation", "track": 6},
        },
        "target": 10,
        "safe": 1,
        "fail_once": None,
        "undo": [],
    }

    channels_mod = types.ModuleType("channels")
    channels_mod.selectedChannel = lambda group, offset: (
        state["selected"][offset] if group == 1 and offset < len(state["selected"]) else -1
    )
    channels_mod.getChannelType = lambda index: state["channels"][index]["type"]
    channels_mod.getChannelName = lambda index: state["channels"][index]["name"]
    channels_mod.getTargetFxTrack = lambda index: state["channels"][index]["track"]

    def set_target(index, target):
        if state["fail_once"] == index:
            state["fail_once"] = None
            raise RuntimeError("mock setter failure")
        state["channels"][index]["track"] = target

    channels_mod.setTargetFxTrack = set_target
    general_mod = types.ModuleType("general")
    general_mod.safeToEdit = lambda: state["safe"]
    general_mod.saveUndo = lambda label, flags: state["undo"].append((label, flags))
    general_mod.getVersion = lambda: 29
    mixer_mod = types.ModuleType("mixer")
    mixer_mod.trackNumber = lambda: state["target"]
    mixer_mod.getTrackName = lambda index: "Mixer " + str(index)
    midi_mod = types.ModuleType("midi")
    midi_mod.CT_Sampler = 1
    midi_mod.CT_Hybrid = 2
    midi_mod.CT_GenPlug = 3
    plugins_mod = types.ModuleType("plugins")
    plugins_mod.getPluginName = lambda index: state["channels"][index]["plugin"]

    mocks = {
        "channels": channels_mod, "general": general_mod, "mixer": mixer_mod,
        "midi": midi_mod, "plugins": plugins_mod,
    }
    previous = {name: sys.modules.get(name) for name in mocks}
    sys.modules.update(mocks)
    try:
        spec = importlib.util.spec_from_file_location("mbp_fl_bridge_mock", script_path)
        bridge = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(bridge)

        def invoke(control):
            event = types.SimpleNamespace(controlNum=control, controlVal=127, handled=False)
            with contextlib.redirect_stdout(io.StringIO()):
                bridge.OnControlChange(event)
            return event

        # Preview is non-mutating; apply changes only supported selected channels.
        before = {i: state["channels"][i]["track"] for i in state["channels"]}
        invoke(bridge.PREVIEW_CC)
        assert {i: state["channels"][i]["track"] for i in state["channels"]} == before
        invoke(bridge.APPLY_CC)
        assert state["channels"][0]["track"] == 10 and state["channels"][1]["track"] == 11
        assert state["channels"][2]["track"] == 6
        assert len(state["undo"]) == 1

        # A changed selection invalidates the pending preview without editing.
        state["channels"][0]["track"] = 4
        state["channels"][1]["track"] = 5
        invoke(bridge.PREVIEW_CC)
        state["selected"] = [1, 0, 2]
        invoke(bridge.APPLY_CC)
        assert state["channels"][0]["track"] == 4 and state["channels"][1]["track"] == 5

        # Unsafe host state refuses the edit.
        state["selected"] = [0, 1]
        state["safe"] = 0
        invoke(bridge.PREVIEW_CC)
        invoke(bridge.APPLY_CC)
        assert state["channels"][0]["track"] == 4 and state["channels"][1]["track"] == 5
        state["safe"] = 1

        # A partial setter failure restores and verifies earlier changes.
        invoke(bridge.PREVIEW_CC)
        state["fail_once"] = 1
        invoke(bridge.APPLY_CC)
        assert state["channels"][0]["track"] == 4 and state["channels"][1]["track"] == 5

        # Preview expires if the destination changes.
        invoke(bridge.PREVIEW_CC)
        state["target"] = 11
        invoke(bridge.APPLY_CC)
        assert state["channels"][0]["track"] == 4 and state["channels"][1]["track"] == 5
        # A full 20-instrument batch maps to 20 distinct Mixer destinations.
        state["channels"] = {
            i: {"name": "Instrument " + str(i + 1), "type": 1,
                "plugin": "FLEX", "track": 0} for i in range(20)
        }
        state["selected"] = list(range(20))
        state["target"] = 30
        invoke(bridge.PREVIEW_CC)
        invoke(bridge.APPLY_CC)
        assert [state["channels"][i]["track"] for i in range(20)] == list(range(30, 50))

        # More than 20 selected instruments is rejected without touching routes.
        state["channels"][20] = {"name": "Instrument 21", "type": 1, "plugin": "FLEX", "track": 0}
        state["selected"] = list(range(21))
        before = {i: state["channels"][i]["track"] for i in state["selected"]}
        invoke(bridge.PREVIEW_CC)
        assert {i: state["channels"][i]["track"] for i in state["selected"]} == before
    finally:
        for name, module in previous.items():
            if module is None:
                sys.modules.pop(name, None)
            else:
                sys.modules[name] = module


run_mock_runtime_tests()
print("FL Studio bridge mocked callback/rollback tests passed.")
