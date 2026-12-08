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
if "Patcher Map modules/cables are not modified" not in source:
    raise SystemExit("Patcher graph limitation must remain explicit")
doc = (root / "FLStudio" / "MAD_BOY_PRAKASH" / "README.md").read_text(encoding="utf-8")
if "inspection-only mode" not in doc:
    raise SystemExit("Old-host inspection-only limitation must be documented")
print("FL Studio bridge static validation passed.")
