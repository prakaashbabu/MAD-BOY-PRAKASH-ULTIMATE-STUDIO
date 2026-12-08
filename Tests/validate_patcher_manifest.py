#!/usr/bin/env python3
"""Validate logical Patcher routing manifest; this is not a native .fst parser."""
import json
from pathlib import Path

path = Path(__file__).resolve().parents[1] / "PatcherTemplates" / "standard_instrument_rack.json"
data = json.loads(path.read_text(encoding="utf-8"))
if data.get("format") != "mbp-patcher-routing-manifest" or data.get("format_version") != 1:
    raise SystemExit("Unsupported manifest format/version")
if data.get("status") != "logical_blueprint_not_a_native_fst_preset":
    raise SystemExit("Manifest must identify itself as a logical blueprint")

nodes, links = data.get("nodes", []), data.get("links", [])
node_map = {node.get("id"): node for node in nodes}
if len(node_map) != len(nodes) or None in node_map:
    raise SystemExit("Node IDs must be present and unique")
host_inputs = [n for n in nodes if n.get("role") == "fl_studio_input"]
host_outputs = [n for n in nodes if n.get("role") == "fl_studio_output"]
instruments = [n for n in nodes if n.get("role") == "instrument_slot"]
if len(host_inputs) != 1 or len(host_outputs) != 1 or not instruments:
    raise SystemExit("Requires one host input, one host output, and instrument slots")
slots = [n.get("slot") for n in instruments]
if len(set(slots)) != len(slots) or any(not isinstance(s, int) or s < 1 for s in slots):
    raise SystemExit("Instrument slots must be unique positive integers")
link_ids = [link.get("id") for link in links]
if None in link_ids or len(set(link_ids)) != len(link_ids):
    raise SystemExit("Link IDs must be present and unique")

event_targets, audio_sources = set(), set()
for link in links:
    source, target = node_map.get(link.get("from")), node_map.get(link.get("to"))
    if source is None or target is None:
        raise SystemExit("Link endpoint references an unknown node")
    if link.get("kind") == "event":
        if source.get("role") != "fl_studio_input" or target.get("role") != "instrument_slot":
            raise SystemExit("Event links must run from host input to instrument")
        if link.get("from_port") != "events" or link.get("to_port") != "midi_in":
            raise SystemExit("Unexpected logical Event port labels")
        event_targets.add(target["id"])
    elif link.get("kind") == "audio":
        if source.get("role") != "instrument_slot" or target.get("role") != "fl_studio_output":
            raise SystemExit("Audio links must run from instrument to host output")
        if link.get("from_port") != "audio_out" or link.get("to_port") != "audio_in":
            raise SystemExit("Unexpected logical Audio port labels")
        if link.get("mix") != "sum":
            raise SystemExit("Audio returns must declare sum mixing")
        audio_sources.add(source["id"])
    else:
        raise SystemExit("Unknown link kind: " + str(link.get("kind")))

for instrument in instruments:
    if instrument["id"] not in event_targets:
        raise SystemExit("Missing Event input for " + instrument["id"])
    if instrument["id"] not in audio_sources:
        raise SystemExit("Missing Audio return for " + instrument["id"])
print("Patcher routing manifest validation passed.")
