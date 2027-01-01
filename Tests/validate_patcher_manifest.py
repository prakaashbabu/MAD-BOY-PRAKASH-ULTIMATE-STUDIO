#!/usr/bin/env python3
"""Validate direct 20-port Patcher routing; deliberately not a native .fst parser."""
import copy
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "PatcherTemplates" / "standard_instrument_rack.json"


def validate(data):
    def require(condition, message):
        if not condition:
            raise ValueError(message)

    require(data.get("format") == "mbp-patcher-routing-manifest", "Unsupported manifest format")
    require(data.get("format_version") == 4, "Unsupported manifest version")
    require(data.get("status") == "logical_blueprint_direct_event_ports_not_a_native_fst_preset",
            "Manifest must identify itself as a logical direct-port blueprint")
    capacity = data.get("capacity", {})
    minimum, default, maximum = (capacity.get(k) for k in
                                 ("minimum_instruments", "default_instruments", "maximum_instruments"))
    require(all(isinstance(x, int) and not isinstance(x, bool)
                for x in (minimum, default, maximum)), "Capacity values must be integers")
    require(1 <= minimum <= default == maximum == 20, "Direct-port rack must define exactly 20 maximum slots")

    safety = data.get("safety", {})
    for key in ("preview_required", "explicit_confirmation_required_before_apply",
                "capture_project_and_routing_snapshot_before_apply", "preserve_existing_plugins_and_presets",
                "preserve_unrelated_routes", "rollback_on_partial_failure", "never_guess_native_fst_serialization"):
        require(safety.get(key) is True, "Required safety policy must be true: " + key)

    nodes, links = data.get("nodes"), data.get("links")
    require(isinstance(nodes, list) and isinstance(links, list), "Nodes and links must be lists")
    ids = [n.get("id") for n in nodes]
    require(all(isinstance(x, str) and x for x in ids) and len(ids) == len(set(ids)),
            "Node IDs must be unique")
    node_map = {n["id"]: n for n in nodes}
    hosts_in = [n for n in nodes if n.get("role") == "fl_studio_input"]
    hosts_out = [n for n in nodes if n.get("role") == "fl_studio_output"]
    instruments = [n for n in nodes if n.get("role") == "instrument_slot"]
    require(len(hosts_in) == len(hosts_out) == 1, "Requires one FL Studio input and output")
    require(len(instruments) == 20, "Requires exactly 20 independent instrument slots")
    require(not any(n.get("role") == "vfx_script_router" for n in nodes),
            "Pitch-splitting VFX router is not valid for independent FI streams")

    ordered = sorted(instruments, key=lambda n: n.get("slot", -1))
    require([n.get("slot") for n in ordered] == list(range(1, 21)),
            "Instrument slots must be contiguous 1..20")
    require([n.get("event_input_port") for n in ordered] == list(range(1, 21)),
            "Every instrument must own exactly one unique Event port 1..20")
    active_ports = hosts_in[0].get("active_event_ports")
    require(active_ports == list(range(1, 21)), "Host input must activate Event ports 1..20")

    link_ids = [l.get("id") for l in links]
    require(len(link_ids) == len(set(link_ids)), "Link IDs must be unique")
    event_links, audio_links = {}, {}
    for link in links:
        source, target = node_map.get(link.get("from")), node_map.get(link.get("to"))
        require(source is not None and target is not None, "Unknown link endpoint")
        if link.get("kind") == "event":
            require(source.get("role") == "fl_studio_input" and target.get("role") == "instrument_slot",
                    "Event links must connect FL Studio directly to an instrument")
            port = link.get("event_input_port")
            require(port == target.get("event_input_port"), "Event port and slot assignment mismatch")
            require(link.get("from_port") == "event_port_" + str(port).zfill(2),
                    "Event source port label mismatch")
            require(link.get("to_port") == "midi_in", "Event link must target instrument MIDI input")
            require(target["id"] not in event_links, "Duplicate Event link for " + target["id"])
            event_links[target["id"]] = port
        elif link.get("kind") == "audio":
            require(source.get("role") == "instrument_slot" and target.get("role") == "fl_studio_output",
                    "Audio links must connect instrument to FL Studio output")
            require(link.get("mix") == "sum", "Audio returns must declare sum mixing")
            require(source["id"] not in audio_links, "Duplicate Audio return for " + source["id"])
            audio_links[source["id"]] = True
        else:
            raise ValueError("Unknown link kind")
    require(len(event_links) == len(audio_links) == 20, "Every slot requires one Event input and one Audio return")
    for node in ordered:
        require(event_links.get(node["id"]) == node["event_input_port"],
                "Missing or mismatched Event input for " + node["id"])
        require(audio_links.get(node["id"]), "Missing Audio return for " + node["id"])

    require("not a native FL Studio .fst preset" in " ".join(data.get("notes", [])),
            "Native preset limitation must remain explicit")


def run_negative_tests(data):
    cases = []
    broken = copy.deepcopy(data)
    broken["nodes"][-1]["event_input_port"] = 19
    cases.append(("duplicate Event port", broken))
    broken = copy.deepcopy(data)
    broken["links"] = [x for x in broken["links"] if x["id"] != "event_01"]
    cases.append(("missing Event cable", broken))
    broken = copy.deepcopy(data)
    broken["links"][0]["event_input_port"] = 2
    cases.append(("wrong Event port", broken))
    broken = copy.deepcopy(data)
    broken["nodes"] = [n for n in broken["nodes"] if n["id"] != "instrument_20"]
    cases.append(("missing instrument slot", broken))
    broken = copy.deepcopy(data)
    broken["nodes"][2]["role"] = "vfx_script_router"
    cases.append(("legacy pitch splitter in direct-port graph", broken))
    broken = copy.deepcopy(data)
    broken["links"] = [x for x in broken["links"] if x["id"] != "audio_20"]
    cases.append(("missing Audio return", broken))
    broken = copy.deepcopy(data)
    broken["nodes"][0]["active_event_ports"] = list(range(1, 17))
    cases.append(("only 16 ports activated", broken))
    broken = copy.deepcopy(data)
    broken["safety"]["never_guess_native_fst_serialization"] = False
    cases.append(("unsafe native serialization policy", broken))
    for name, candidate in cases:
        try:
            validate(candidate)
        except (ValueError, TypeError, KeyError):
            continue
        raise SystemExit("Negative test unexpectedly passed: " + name)
    print("Direct-port Patcher negative tests passed: " + str(len(cases)))


if __name__ == "__main__":
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    validate(manifest)
    run_negative_tests(manifest)
    print("Patcher direct routing validated: 20 unique Event ports, 20 instrument inputs, 20 summed Audio returns.")
