#!/usr/bin/env python3
"""Inspect nested chunk records inside a native FL Studio Patcher .fst state.

The outer FST container is validated by fl_studio_fst_inspector. Patcher's
plugin-state payload is then walked as records:
    [chunk_id:i32][payload_size:i32][reserved_zero:i32][payload]
Only chunk id 0 is documented as a nested-record container. Unknown non-zero
chunk IDs are preserved as opaque leaves; this tool never rewrites presets.
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path
from typing import Any, Iterator

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from fl_studio_fst_inspector import FstFormatError, _read_varint, inspect_bytes  # noqa: E402

FST_FIXED_HEADER = 22
PLUGIN_STATE_EVENT = 213
CHUNK_HEADER_SIZE = 12
DEFAULT_MAX_DEPTH = 24
DEFAULT_MAX_CHUNKS = 100_000
DEFAULT_MAX_BYTES = 512 * 1024 * 1024


class PatcherChunkError(ValueError):
    """Raised when a nested Patcher chunk stream is malformed."""


def iter_fst_events(data: bytes) -> Iterator[tuple[int, bytes]]:
    """Yield validated (event id, payload) pairs from an FST event stream."""
    inspect_bytes(data)
    event_data = data[FST_FIXED_HEADER:]
    offset = 0
    while offset < len(event_data):
        event_id = event_data[offset]
        offset += 1
        if event_id <= 63:
            size = 1
        elif event_id <= 127:
            size = 2
        elif event_id <= 191:
            size = 4
        else:
            size, prefix_size = _read_varint(event_data, offset)
            offset += prefix_size
        end = offset + size
        if end > len(event_data):
            raise FstFormatError("Event payload extends beyond FLdt data")
        yield event_id, event_data[offset:end]
        offset = end


def extract_patcher_states(data: bytes) -> list[bytes]:
    """Extract plugin-state event payloads after validating the FST container."""
    return [payload for event_id, payload in iter_fst_events(data)
            if event_id == PLUGIN_STATE_EVENT]


def _text_hints(payload: bytes, limit: int = 12) -> list[str]:
    found: list[str] = []
    for encoding in ("utf-16le", "utf-8"):
        decoded = payload.decode(encoding, errors="ignore")
        run: list[str] = []
        for char in decoded:
            if char.isprintable() and char not in "\x0b\x0c":
                run.append(char)
            else:
                value = "".join(run).strip()
                if len(value) >= 4 and value not in found:
                    found.append(value[:160])
                    if len(found) >= limit:
                        return found
                run.clear()
        value = "".join(run).strip()
        if len(value) >= 4 and value not in found:
            found.append(value[:160])
            if len(found) >= limit:
                return found
    return found


def parse_chunk_stream(
    data: bytes,
    *,
    max_depth: int = DEFAULT_MAX_DEPTH,
    max_chunks: int = DEFAULT_MAX_CHUNKS,
) -> list[dict[str, Any]]:
    """Parse the documented chunk envelope without guessing unknown chunk schemas."""
    if not isinstance(data, bytes):
        raise TypeError("data must be bytes")
    if max_depth < 0 or max_chunks < 1:
        raise ValueError("max_depth must be non-negative and max_chunks positive")
    count = 0

    def parse_level(blob: bytes, depth: int) -> list[dict[str, Any]]:
        nonlocal count
        if depth > max_depth:
            raise PatcherChunkError("Nested chunk depth exceeds configured limit")
        items: list[dict[str, Any]] = []
        offset = 0
        while offset < len(blob):
            if len(blob) - offset < CHUNK_HEADER_SIZE:
                raise PatcherChunkError("Trailing bytes shorter than a chunk header")
            chunk_id, payload_size, reserved = struct.unpack_from("<iii", blob, offset)
            offset += CHUNK_HEADER_SIZE
            if chunk_id < 0:
                raise PatcherChunkError("Negative chunk ID is not supported")
            if payload_size < 0:
                raise PatcherChunkError("Negative chunk payload size")
            if reserved != 0:
                raise PatcherChunkError("Chunk reserved field is not zero")
            end = offset + payload_size
            if end > len(blob):
                raise PatcherChunkError("Chunk payload extends beyond its parent")
            payload = blob[offset:end]
            offset = end
            count += 1
            if count > max_chunks:
                raise PatcherChunkError("Chunk count exceeds configured limit")
            item: dict[str, Any] = {
                "id": chunk_id,
                "payload_size": payload_size,
                "container": chunk_id == 0,
            }
            if chunk_id == 0:
                item["children"] = parse_level(payload, depth + 1)
            else:
                item["payload_prefix_hex"] = payload[:48].hex()
                item["text_hints"] = _text_hints(payload)
            items.append(item)
        return items

    return parse_level(data, 0)


def _count_nodes(items: list[dict[str, Any]]) -> int:
    return sum(1 + (_count_nodes(item.get("children", [])) if item["container"] else 0)
               for item in items)


def inspect_fst(path: Path, state_index: int = 0, max_bytes: int = DEFAULT_MAX_BYTES) -> dict[str, Any]:
    data = path.read_bytes()
    if len(data) > max_bytes:
        raise FstFormatError("File exceeds configured size limit")
    report = inspect_bytes(data, max_bytes=max_bytes)
    if not report["patcher_candidate"]:
        raise PatcherChunkError("FST metadata does not identify Patcher; refusing to parse arbitrary plugin state")
    states = extract_patcher_states(data)
    if not states:
        raise PatcherChunkError("No plugin-state event (213) found")
    if state_index < 0 or state_index >= len(states):
        raise PatcherChunkError(f"State index {state_index} is out of range; found {len(states)} state event(s)")
    tree = parse_chunk_stream(states[state_index])
    return {
        "source": str(path),
        "fl_studio_versions": report["fl_studio_versions"],
        "plugin_names": report["plugin_names"],
        "state_index": state_index,
        "state_count": len(states),
        "state_bytes": len(states[state_index]),
        "chunk_count": _count_nodes(tree),
        "chunks": tree,
        "native_graph_generation_ready": False,
        "generation_boundary": (
            "Chunk envelopes are decoded, but module record IDs, connector schemas, "
            "cable endpoint fields and plugin-state writers are not yet established. "
            "Unknown chunks remain opaque and this tool is read-only."
        ),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("preset", type=Path, help="Native Patcher .fst preset")
    parser.add_argument("--state-index", type=int, default=0, help="Plugin-state event index (default: 0)")
    parser.add_argument("--state-out", type=Path, help="Optionally extract the selected opaque state blob")
    parser.add_argument("--output", type=Path, help="Write JSON report (default: stdout)")
    args = parser.parse_args()
    try:
        report = inspect_fst(args.preset, args.state_index)
        if args.state_out:
            states = extract_patcher_states(args.preset.read_bytes())
            args.state_out.parent.mkdir(parents=True, exist_ok=True)
            args.state_out.write_bytes(states[args.state_index])
        encoded = json.dumps(report, indent=2, ensure_ascii=False) + "\n"
        if args.output:
            args.output.parent.mkdir(parents=True, exist_ok=True)
            args.output.write_text(encoded, encoding="utf-8")
        else:
            print(encoded, end="")
        return 0
    except (OSError, ValueError, FstFormatError, PatcherChunkError) as exc:
        print(f"patcher chunk inspection failed: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
