#!/usr/bin/env python3
"""Static validation for the optional FL Studio MIDI controller script."""
import ast
from pathlib import Path

script_path = Path(__file__).resolve().parents[1] / "FLStudio" / "MAD_BOY_PRAKASH" / "device_MadBoyPrakash.py"
source = script_path.read_text(encoding="utf-8")
tree = ast.parse(source, filename=str(script_path))

functions = {node.name for node in tree.body if isinstance(node, ast.FunctionDef)}
required = {"OnInit", "OnDeInit", "OnControlChange", "preview_routing", "apply_preview", "_same_preview"}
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

if "Patcher Map modules/cables are not modified" not in source:
    raise SystemExit("Patcher graph limitation must remain explicit")
print("FL Studio bridge static validation passed.")
