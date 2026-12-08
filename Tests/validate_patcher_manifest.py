#!/usr/bin/env python3
"""Validate the logical Patcher routing manifest; not a native .fst parser."""
import copy
import json
from pathlib import Path

MANIFEST = Path(__file__).resolve().parents[1] / "PatcherTemplates" / "standard_instrument_rack.json"


def validate(data):
    def require(condition, message):
        if not condition:
            raise ValueError(message)

    require(data.get("format") == "mbp-patcher-routing-manifest", "Unsupported manifest format")
    require(data.get("format_version") == 2, "Unsupported manifest version")
    require(data.get("status") == "logical_blueprint_not_a_native_fst_preset",
            "Manifest must identify itself as a logical blueprint")

    capacity = data.get("capacity", {})
    minimum = capacity.get("minimum_instruments")
    default = capacity.get("default_instruments")
    maximum = capacity.get("maximum_instruments")
    require(all(isinstance(x, int) and not isinstance(x, bool) for x in (minimum, default, maximum)),
            "Instrument capacity values must be integers")
    require(1 <= minimum <= default <= maximum <= 16, "Invalid instrument capacity range")

    safety = data.get("safety", {})
    for key in ("preview_required", "explicit_confirmation_required_before_apply",
                "capture_project_and_routing_snapshot_before_apply",
                "preserve_existing_plugins_and_presets", "preserve_unrelated_routes",
                "rollback_on_partial_failure", "never_guess_native_fst_serialization"):
        require(safety.get(key) is True, "Required safety policy must be true: " + key)

    groups = data.get("routing_groups", [])
    group_ids = [g.get("id") for g in groups]
    require(bool(groups) and all(isinstance(x, str) and x for x in group_ids),
            "Routing groups require non-empty IDs")
    require(len(set(group_ids)) == len(group_ids), "Routing group IDs must be unique")

    nodes, links = data.get("nodes", []), data.get("links", [])
    require(isinstance(nodes, list) and isinstance(links, list), "Nodes and links must be lists")
    node_ids = [n.get("id") for n in nodes]
    require(all(isinstance(x, str) and x for x in node_ids), "Node IDs must be non-empty strings")
    require(len(set(node_ids)) == len(node_ids), "Node IDs must be unique")
    node_map = {n["id"]: n for n in nodes}

    host_inputs = [n for n in nodes if n.get("role") == "fl_studio_input"]
    host_outputs = [n for n in nodes if n.get("role") == "fl_studio_output"]
    instruments = [n for n in nodes if n.get("role") == "instrument_slot"]
    require(len(host_inputs) == 1 and len(host_outputs) == 1,
            "Requires exactly one host input and one host output")
    require(minimum <= len(instruments) <= maximum, "Instrument count outside declared capacity")

    slots = [n.get("slot") for n in instruments]
    require(all(isinstance(s, int) and not isinstance(s, bool) and minimum <= s <= maximum for s in slots),
            "Instrument slots must be valid positive integers within capacity")
    require(len(set(slots)) == len(slots), "Instrument slots must be unique")
    track_ids = [node.get("track_id") for node in instruments]
    midi_channels = [node.get("midi_channel") for node in instruments]
    require(all(isinstance(x, str) and x for x in track_ids),
            "Every default instrument slot must map to a named MAD BOY track")
    require(len(set(track_ids)) == len(track_ids), "Track mappings must be unique")
    require(all(isinstance(ch, int) and not isinstance(ch, bool) and 1 <= ch <= 16
                for ch in midi_channels), "MIDI channel filters must be in range 1..16")
    require(len(set(midi_channels)) == len(midi_channels),
            "Each default instrument slot must use a unique MIDI channel")

    for node in instruments:
        require(node.get("routing_group") in group_ids,
                "Instrument references an unknown routing group: " + node["id"])
        require(node.get("plugin_ref") is None or isinstance(node.get("plugin_ref"), str),
                "plugin_ref must be null or a string")

    link_ids = [link.get("id") for link in links]
    require(all(isinstance(x, str) and x for x in link_ids), "Link IDs must be non-empty strings")
    require(len(set(link_ids)) == len(link_ids), "Link IDs must be unique")

    event_targets, audio_sources = set(), set()
    for link in links:
        source, target = node_map.get(link.get("from")), node_map.get(link.get("to"))
        require(source is not None and target is not None, "Link endpoint references an unknown node")
        if link.get("kind") == "event":
            require(source.get("role") == "fl_studio_input" and target.get("role") == "instrument_slot",
                    "Event links must run from host input to instrument")
            require(link.get("from_port") == "events" and link.get("to_port") == "midi_in",
                    "Unexpected logical Event port labels")
            require(link.get("midi_channel") == target.get("midi_channel"),
                    "Event link channel must match its instrument slot filter")
            event_targets.add(target["id"])
        elif link.get("kind") == "audio":
            require(source.get("role") == "instrument_slot" and target.get("role") == "fl_studio_output",
                    "Audio links must run from instrument to host output")
            require(link.get("from_port") == "audio_out" and link.get("to_port") == "audio_in",
                    "Unexpected logical Audio port labels")
            require(link.get("mix") == "sum", "Audio returns must declare sum mixing")
            require(link.get("routing_group") == source.get("routing_group"),
                    "Audio link routing group must match its instrument")
            audio_sources.add(source["id"])
        else:
            raise ValueError("Unknown link kind: " + str(link.get("kind")))

    for instrument in instruments:
        require(instrument["id"] in event_targets, "Missing Event input for " + instrument["id"])
        require(instrument["id"] in audio_sources, "Missing Audio return for " + instrument["id"])


def run_negative_tests(data):
    cases = []
    broken = copy.deepcopy(data)
    broken["links"] = [x for x in broken["links"] if x["id"] != "event_1"]
    cases.append(("missing Event input", broken))

    broken = copy.deepcopy(data)
    broken["links"] = [x for x in broken["links"] if x["id"] != "audio_1"]
    cases.append(("missing Audio return", broken))

    broken = copy.deepcopy(data)
    broken["nodes"].append(copy.deepcopy(broken["nodes"][-1]))
    cases.append(("duplicate node ID", broken))

    broken = copy.deepcopy(data)
    broken["links"][0]["to"] = "missing_node"
    cases.append(("unknown node endpoint", broken))

    broken = copy.deepcopy(data)
    broken["nodes"][-1]["slot"] = broken["nodes"][0].get("slot", 1)
    cases.append(("duplicate instrument slot", broken))

    broken = copy.deepcopy(data)
    broken["links"][-1]["id"] = broken["links"][0]["id"]
    cases.append(("duplicate link ID", broken))

    broken = copy.deepcopy(data)
    broken["nodes"][-1]["midi_channel"] = broken["nodes"][0].get("midi_channel", 1)
    cases.append(("duplicate MIDI channel assignment", broken))

    broken = copy.deepcopy(data)
    broken["links"][0]["midi_channel"] = 16
    cases.append(("event channel does not match slot filter", broken))

    for name, candidate in cases:
        try:
            validate(candidate)
        except ValueError:
            continue
        raise SystemExit("Negative test unexpectedly passed: " + name)
    print("Patcher manifest negative tests passed: " + str(len(cases)))


if __name__ == "__main__":
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    validate(manifest)
    run_negative_tests(manifest)
    print("Patcher routing manifest validation passed.")
