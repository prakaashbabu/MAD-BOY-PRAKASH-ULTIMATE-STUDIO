#!/usr/bin/env python3
"""Synthetic safety tests for the read-only FL Studio FST container inspector."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from fl_studio_fst_inspector import FstFormatError, inspect_bytes


def variable_event(event_id, payload):
    size = len(payload)
    encoded = bytearray()
    while size >= 0x80:
        encoded.append((size & 0x7F) | 0x80)
        size >>= 7
    encoded.append(size)
    return bytes([event_id]) + bytes(encoded) + payload


def make_fst(events, fmt=0x30):
    event_data = b"".join(events)
    header = struct.pack("<4sIhHH", b"FLhd", 6, fmt, 0, 96)
    return header + b"FLdt" + struct.pack("<I", len(event_data)) + event_data


class FstInspectorTests(unittest.TestCase):
    def test_valid_plugin_state_container(self):
        embedded = "Fruity Parametric EQ 2".encode("utf-16le") + b"\x00\x00"
        data = make_fst([
            variable_event(199, b"20.7.2\x00"),
            variable_event(201, "Patcher".encode("utf-16le") + b"\x00\x00"),
            variable_event(203, b"Patcher\x00"),
            variable_event(213, b"opaque-state\x00\x00" + embedded),
        ])
        report = inspect_bytes(data)
        self.assertTrue(report["valid_container"])
        self.assertEqual(report["format_name"], "plugin_state")
        self.assertEqual(report["fl_studio_versions"], ["20.7.2"])
        self.assertTrue(report["patcher_candidate"])
        self.assertEqual(report["opaque_plugin_state_events"], 1)
        self.assertIn("Fruity Parametric EQ 2", report["embedded_state_text_hints"])
        self.assertFalse(report["embedded_state_text_is_graph_data"])
        self.assertFalse(report["patcher_graph_decoded"])

    def test_rejects_wrong_magic(self):
        data = bytearray(make_fst([]))
        data[0:4] = b"NOPE"
        with self.assertRaises(FstFormatError):
            inspect_bytes(bytes(data))

    def test_rejects_wrong_declared_length(self):
        data = bytearray(make_fst([variable_event(213, b"state")]))
        data[18:22] = struct.pack("<I", 999)
        with self.assertRaises(FstFormatError):
            inspect_bytes(bytes(data))

    def test_rejects_truncated_variable_payload(self):
        data = make_fst([bytes([213, 10]) + b"short"])
        with self.assertRaises(FstFormatError):
            inspect_bytes(data)

    def test_rejects_overlong_varint(self):
        data = make_fst([bytes([213]) + bytes([0x80] * 5)])
        with self.assertRaises(FstFormatError):
            inspect_bytes(data)

    def test_rejects_size_limit(self):
        data = make_fst([])
        with self.assertRaises(FstFormatError):
            inspect_bytes(data, max_bytes=len(data) - 1)


if __name__ == "__main__":
    unittest.main()
