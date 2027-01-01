#!/usr/bin/env python3
"""Read-only structural inspector for FL Studio .fst containers.

Validates the outer FLhd/FLdt event stream and reports recognized metadata.
For Patcher presets it also extracts bounded UTF-16LE text hints from the
opaque plugin-state blob; it does not decode modules, connectors or cables.
"""
from __future__ import annotations

import argparse
import json
import struct
from collections import Counter
from pathlib import Path
from typing import Any

HEADER_SIZE = 18
DEFAULT_MAX_BYTES = 512 * 1024 * 1024
MAX_EMBEDDED_STRINGS = 128
MAX_EMBEDDED_STRING_CHARS = 160
KNOWN_FORMATS = {
    0x20: "channel_state",
    0x30: "plugin_state",
    0x31: "generator_state",
    0x32: "effect_state",
    0x40: "insert_state",
}
EVENT_VERSION = 199
EVENT_PLUGIN_INTERNAL_NAME = 201
EVENT_PLUGIN_DISPLAY_NAME = 203
EVENT_PLUGIN_STATE = 213


class FstFormatError(ValueError):
    """Raised when the FST container is malformed or exceeds safety limits."""


def _read_varint(data: bytes, offset: int) -> tuple[int, int]:
    value = 0
    for index in range(5):
        position = offset + index
        if position >= len(data):
            raise FstFormatError("Truncated variable-length event size")
        byte = data[position]
        value |= (byte & 0x7F) << (7 * index)
        if not byte & 0x80:
            if value > 0xFFFFFFFF:
                raise FstFormatError("Variable-length event size exceeds 32-bit limit")
            return value, index + 1
    raise FstFormatError("Variable-length event size uses more than five bytes")


def _decode_text(payload: bytes, encoding: str) -> str | None:
    try:
        value = payload.decode(encoding, errors="strict").rstrip("\x00").strip()
    except UnicodeDecodeError:
        return None
    if not value or any(ord(char) < 32 and char not in "\t\r\n" for char in value):
        return None
    return value[:256]


def _extract_utf16le_hints(payload: bytes) -> list[str]:
    """Extract bounded printable UTF-16LE runs; these are hints, not graph nodes."""
    found: list[str] = []
    seen: set[str] = set()
    current: list[str] = []

    def finish() -> None:
        value = "".join(current).strip()
        current.clear()
        if len(value) >= 4 and value not in seen and len(found) < MAX_EMBEDDED_STRINGS:
            seen.add(value)
            found.append(value[:MAX_EMBEDDED_STRING_CHARS])

    for offset in range(0, len(payload) - 1, 2):
        codepoint = payload[offset] | (payload[offset + 1] << 8)
        if 32 <= codepoint <= 126 or codepoint in (9, 10, 13):
            current.append(chr(codepoint))
            if len(current) > MAX_EMBEDDED_STRING_CHARS:
                finish()
        else:
            finish()
            if len(found) >= MAX_EMBEDDED_STRINGS:
                break
    finish()
    return found


def inspect_bytes(data: bytes, max_bytes: int = DEFAULT_MAX_BYTES) -> dict[str, Any]:
    if not isinstance(data, bytes):
        raise TypeError("data must be bytes")
    if max_bytes <= 0:
        raise ValueError("max_bytes must be positive")
    if len(data) > max_bytes:
        raise FstFormatError("File exceeds configured size limit")
    if len(data) < HEADER_SIZE:
        raise FstFormatError("File is shorter than the FLhd/FLdt headers")

    magic, header_payload_size, fmt, channel_count, ppq = struct.unpack("<4sIhHH", data[:14])
    if magic != b"FLhd":
        raise FstFormatError("Missing FLhd header")
    if header_payload_size != 6:
        raise FstFormatError("Unexpected FLhd header payload size")
    if fmt not in KNOWN_FORMATS:
        raise FstFormatError("Unsupported or unknown FST file format: " + str(fmt))
    if data[14:18] != b"FLdt":
        raise FstFormatError("Missing FLdt data chunk")

    declared_size = struct.unpack("<I", data[18:22])[0] if len(data) >= 22 else None
    if declared_size is None:
        raise FstFormatError("Truncated FLdt length field")
    event_data = data[22:]
    if declared_size != len(event_data):
        raise FstFormatError("FLdt declared size does not match remaining file bytes")

    counts: Counter[int] = Counter()
    versions: list[str] = []
    plugin_names: list[str] = []
    embedded_state_strings: list[str] = []
    opaque_state_bytes = 0
    opaque_state_events = 0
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
        payload = event_data[offset:end]
        offset = end
        counts[event_id] += 1

        if event_id == EVENT_VERSION:
            text = _decode_text(payload, "utf-8")
            if text:
                versions.append(text)
        elif event_id in (EVENT_PLUGIN_INTERNAL_NAME, EVENT_PLUGIN_DISPLAY_NAME):
            text = _decode_text(payload, "utf-16le") or _decode_text(payload, "utf-8")
            if text and text not in plugin_names:
                plugin_names.append(text)
        elif event_id == EVENT_PLUGIN_STATE:
            opaque_state_events += 1
            opaque_state_bytes += len(payload)
            for hint in _extract_utf16le_hints(payload):
                if hint not in embedded_state_strings:
                    embedded_state_strings.append(hint)
                if len(embedded_state_strings) >= MAX_EMBEDDED_STRINGS:
                    break

    patcher_candidate = any("patcher" in name.casefold() for name in plugin_names)
    return {
        "valid_container": True,
        "format_code": fmt,
        "format_name": KNOWN_FORMATS[fmt],
        "channel_count": channel_count,
        "ppq": ppq,
        "file_size_bytes": len(data),
        "event_stream_bytes": len(event_data),
        "event_count": sum(counts.values()),
        "event_counts": {str(key): counts[key] for key in sorted(counts)},
        "fl_studio_versions": versions,
        "plugin_names": plugin_names,
        "patcher_candidate": patcher_candidate,
        "opaque_plugin_state_events": opaque_state_events,
        "opaque_plugin_state_bytes": opaque_state_bytes,
        "embedded_state_text_hints": embedded_state_strings,
        "embedded_state_text_is_graph_data": False,
        "patcher_graph_decoded": False,
        "graph_status": (
            "Patcher identity recognized; embedded text hints may expose UI labels or plugin names, "
            "but module instances, connectors and cable endpoints remain opaque."
            if patcher_candidate
            else "No Patcher identity was recognized; nested plugin state remains opaque."
        ),
        "safety": "Read-only inspection; input bytes are never modified.",
    }


def inspect_file(path: Path, max_bytes: int = DEFAULT_MAX_BYTES) -> dict[str, Any]:
    if not path.is_file():
        raise FstFormatError("Input path is not a regular file")
    size = path.stat().st_size
    if size > max_bytes:
        raise FstFormatError("File exceeds configured size limit")
    return inspect_bytes(path.read_bytes(), max_bytes=max_bytes)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("preset", type=Path, help="FL Studio .fst preset to inspect")
    parser.add_argument("--max-bytes", type=int, default=DEFAULT_MAX_BYTES)
    args = parser.parse_args()
    try:
        report = inspect_file(args.preset, max_bytes=args.max_bytes)
    except (OSError, FstFormatError, ValueError) as exc:
        parser.error(str(exc))
    print(json.dumps(report, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
