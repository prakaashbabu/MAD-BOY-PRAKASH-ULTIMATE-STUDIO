#!/usr/bin/env python3
"""Validate the 20-zone logical Patcher routing manifest; not a native .fst parser."""
import copy
import json
from pathlib import Path
import ast
import importlib.util
import sys
import types

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "PatcherTemplates" / "standard_instrument_rack.json"
VFX_SCRIPT = ROOT / "PatcherTemplates" / "MBP_20_Zone_Event_Router.py"


def validate(data):
    def require(condition, message):
        if not condition:
            raise ValueError(message)
    require(data.get("format") == "mbp-patcher-routing-manifest", "Unsupported manifest format")
    require(data.get("format_version") == 3, "Unsupported manifest version")
    require(data.get("status") == "logical_blueprint_not_a_native_fst_preset", "Must identify as logical blueprint")
    capacity = data.get("capacity", {})
    minimum, default, maximum = (capacity.get(k) for k in ("minimum_instruments", "default_instruments", "maximum_instruments"))
    require(all(isinstance(x, int) and not isinstance(x, bool) for x in (minimum, default, maximum)), "Capacity must be integers")
    require(1 <= minimum <= default <= maximum <= 20, "Invalid capacity")
    safety = data.get("safety", {})
    for key in ("preview_required", "explicit_confirmation_required_before_apply", "capture_project_and_routing_snapshot_before_apply",
                "preserve_existing_plugins_and_presets", "preserve_unrelated_routes", "rollback_on_partial_failure", "never_guess_native_fst_serialization"):
        require(safety.get(key) is True, "Required safety policy must be true: " + key)
    nodes, links = data.get("nodes", []), data.get("links", [])
    require(isinstance(nodes, list) and isinstance(links, list), "Nodes and links must be lists")
    ids = [n.get("id") for n in nodes]
    require(all(isinstance(x, str) and x for x in ids) and len(ids) == len(set(ids)), "Node IDs must be unique")
    node_map = {n["id"]: n for n in nodes}
    hosts_in = [n for n in nodes if n.get("role") == "fl_studio_input"]
    hosts_out = [n for n in nodes if n.get("role") == "fl_studio_output"]
    routers = [n for n in nodes if n.get("role") == "vfx_script_router"]
    instruments = [n for n in nodes if n.get("role") == "instrument_slot"]
    require(len(hosts_in) == len(hosts_out) == len(routers) == 1, "Requires one host input, output and VFX router")
    require(minimum <= len(instruments) <= maximum, "Instrument count outside capacity")
    slots = [n.get("slot") for n in instruments]
    require(sorted(slots) == list(range(1, len(instruments) + 1)), "Slots must be contiguous and unique")
    outputs = [n.get("event_output_index") for n in instruments]
    require(sorted(outputs) == list(range(len(instruments))), "Event output indices must be unique 0-based values")
    for n in instruments:
        require(n.get("routing_group") == "main_instrument_mix", "Unknown routing group")
        require(0 <= n.get("note_min", -1) <= n.get("note_max", -1) <= 127, "Invalid MIDI note range")
        require(n.get("event_output_index") == n.get("slot") - 1, "Slot and Event output index must remain aligned")
    link_ids = [l.get("id") for l in links]
    require(len(link_ids) == len(set(link_ids)), "Link IDs must be unique")
    event_input_count, event_link_count, audio_link_count = 0, 0, 0
    event_targets, audio_sources = set(), set()
    for link in links:
        source, target = node_map.get(link.get("from")), node_map.get(link.get("to"))
        require(source is not None and target is not None, "Unknown link endpoint")
        if link.get("kind") == "event_input":
            require(source.get("role") == "fl_studio_input" and target.get("role") == "vfx_script_router", "Host events must feed VFX router")
            event_input_count += 1
        elif link.get("kind") == "event":
            require(source.get("role") == "vfx_script_router" and target.get("role") == "instrument_slot", "Event output must feed instrument")
            require(link.get("event_output_index") == target.get("event_output_index"), "Output index mismatch")
            require(link.get("from_port") == "output_" + str(target.get("event_output_index")).zfill(2), "Event source port does not match its output index")
            require(link.get("note_min") == target.get("note_min") and link.get("note_max") == target.get("note_max"), "Note zone mismatch")
            event_link_count += 1
            require(target["id"] not in event_targets, "Duplicate Event destination for " + target["id"])
            event_targets.add(target["id"])
        elif link.get("kind") == "audio":
            require(source.get("role") == "instrument_slot" and target.get("role") == "fl_studio_output", "Audio return must reach host output")
            require(link.get("mix") == "sum", "Audio returns must declare sum mixing")
            audio_link_count += 1
            require(source["id"] not in audio_sources, "Duplicate Audio return for " + source["id"])
            audio_sources.add(source["id"])
        else:
            raise ValueError("Unknown link kind")
    require(event_input_count == 1, "Exactly one host Event input is required")
    require(event_link_count == len(instruments), "Exactly one Event link is required per instrument")
    require(audio_link_count == len(instruments), "Exactly one Audio link is required per instrument")
    require(len(event_targets) == len(instruments), "Each instrument must have exactly one Event destination")
    require(len(audio_sources) == len(instruments), "Each instrument must have exactly one Audio return")
    for n in instruments:
        require(n["id"] in event_targets, "Missing Event output for " + n["id"])
        require(n["id"] in audio_sources, "Missing Audio return for " + n["id"])
    ordered = sorted(instruments, key=lambda node: node["slot"])
    require(ordered[0]["note_min"] == 0 and ordered[-1]["note_max"] == 127, "Default pitch zones must cover the complete MIDI note range")
    for left, right in zip(ordered, ordered[1:]):
        require(left["note_max"] + 1 == right["note_min"], "Default pitch zones must be contiguous and non-overlapping")


def run_negative_tests(data):
    cases = []
    broken = copy.deepcopy(data); broken["links"] = [x for x in broken["links"] if x["id"] != "event_01"]; cases.append(("missing event output", broken))
    broken = copy.deepcopy(data); broken["nodes"][-1]["event_output_index"] = 0; cases.append(("duplicate event output", broken))
    broken = copy.deepcopy(data); broken["links"][0]["to"] = "missing_node"; cases.append(("unknown endpoint", broken))
    broken = copy.deepcopy(data); broken["nodes"][-1]["note_max"] = 128; cases.append(("invalid MIDI note zone", broken))
    broken = copy.deepcopy(data); broken["links"][1]["from_port"] = "output_19"; cases.append(("wrong Event source port", broken))
    broken = copy.deepcopy(data); broken["links"].append(copy.deepcopy(broken["links"][1])); broken["links"][-1]["id"] = "duplicate_event"; cases.append(("duplicate Event destination", broken))
    broken = copy.deepcopy(data); audio = next(x for x in broken["links"] if x["kind"] == "audio"); duplicate = copy.deepcopy(audio); duplicate["id"] = "duplicate_audio"; broken["links"].append(duplicate); cases.append(("duplicate Audio return", broken))
    broken = copy.deepcopy(data); slot2 = next(x for x in broken["nodes"] if x.get("role") == "instrument_slot" and x["slot"] == 2); slot2["note_min"] = 7; slot2_link = next(x for x in broken["links"] if x.get("kind") == "event" and x["to"] == slot2["id"]); slot2_link["note_min"] = 7; cases.append(("non-contiguous pitch zones", broken))
    broken = copy.deepcopy(data); broken["safety"]["rollback_on_partial_failure"] = False; cases.append(("rollback safety disabled", broken))
    broken = copy.deepcopy(data); broken["capacity"]["maximum_instruments"] = 21; cases.append(("capacity exceeds router limit", broken))
    for name, candidate in cases:
        try:
            validate(candidate)
        except (ValueError, TypeError):
            continue
        raise SystemExit("Negative test unexpectedly passed: " + name)
    print("Patcher manifest negative tests passed: " + str(len(cases)))


def run_vfx_router_tests():
    # Load the router against a tiny mock of FL Studio's VFX Script context.
    router_path = VFX_SCRIPT
    mock_vfx = types.ModuleType("flvfx")
    state = {"ranges": {}}

    class MockForm:
        def getInputValue(self, name):
            return state["ranges"][name]

    mock_vfx.context = types.SimpleNamespace(form=MockForm(), voices=[])
    mock_vfx.Voice = type("Voice", (), {})
    mock_vfx.ScriptDialog = type("ScriptDialog", (), {})
    previous = sys.modules.get("flvfx")
    sys.modules["flvfx"] = mock_vfx
    try:
        spec = importlib.util.spec_from_file_location("mbp_vfx_router_test", router_path)
        router = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(router)

        ranges = [router._default_note_range(slot) for slot in range(20)]
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        manifest_slots = sorted((n for n in manifest["nodes"] if n.get("role") == "instrument_slot"), key=lambda node: node["slot"])
        assert len(manifest_slots) == router.SLOT_COUNT
        assert [(node["note_min"], node["note_max"]) for node in manifest_slots] == ranges
        assert [node["event_output_index"] for node in manifest_slots] == list(range(router.SLOT_COUNT))
        assert ranges[0][0] == 0 and ranges[-1][1] == 127
        assert all(ranges[i][1] + 1 == ranges[i + 1][0] for i in range(19))
        assert all(0 <= low <= high <= 127 for low, high in ranges)

        # Initialise every dialog control before asking the router to inspect
        # a note: the production script reads all twenty controls on each call.
        for slot, (low, high) in enumerate(ranges):
            group = "Slot " + str(slot + 1).zfill(2)
            state["ranges"][group + ": Low"] = low
            state["ranges"][group + ": High"] = high

        for slot, (low, high) in enumerate(ranges):
            assert router._output_for_note(low) == slot
            assert router._output_for_note(high) == slot

        # Every MIDI note must resolve to exactly one output in the default map.
        for note in range(128):
            assert len(router._matching_outputs(note)) == 1

        for note in range(128):
            expected = next(i for i, (low, high) in enumerate(ranges) if low <= note <= high)
            assert router._output_for_note(note) == expected
        assert router._output_for_note(-1) == -1
        assert router._output_for_note(128) == -1

        # Isolate the two test zones; the remaining slots must not retain
        # their default ranges, otherwise they can create unrelated overlaps.
        for slot in range(20):
            group = "Slot " + str(slot + 1).zfill(2)
            # The router clamps dialog values to 0..127; use a reversed pair.
            state["ranges"][group + ": Low"] = 1
            state["ranges"][group + ": High"] = 0

        # Overlapping zones are ambiguous and must never route by slot order.
        state["ranges"]["Slot 01: Low"] = 60
        state["ranges"]["Slot 01: High"] = 72
        state["ranges"]["Slot 02: Low"] = 65
        state["ranges"]["Slot 02: High"] = 80
        assert router._matching_outputs(59) == ()
        assert router._matching_outputs(64) == (0,)
        assert router._matching_outputs(65) == (0, 1)
        assert router._output_for_note(65) == -1
        assert router._output_for_note(72) == -1
        assert router._output_for_note(73) == 1

        # Reversed ranges are ignored, while the other slot remains valid.
        state["ranges"]["Slot 01: Low"] = 90
        state["ranges"]["Slot 01: High"] = 80
        state["ranges"]["Slot 02: Low"] = 0
        state["ranges"]["Slot 02: High"] = 127
        assert router._matching_outputs(85) == (1,)
        assert router._output_for_note(85) == 1
    finally:
        if previous is None:
            sys.modules.pop("flvfx", None)
        else:
            sys.modules["flvfx"] = previous
    print("VFX router tests passed: all 128 MIDI notes map once across 20 contiguous zones.")


if __name__ == "__main__":
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    validate(manifest)
    run_negative_tests(manifest)
    run_vfx_router_tests()
    ast.parse(VFX_SCRIPT.read_text(encoding="utf-8"), filename=str(VFX_SCRIPT))
    print("20-zone VFX Script syntax and logical Patcher manifest validation passed.")
