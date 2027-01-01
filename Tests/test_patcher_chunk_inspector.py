#!/usr/bin/env python3
"""Synthetic tests for the read-only Patcher nested chunk walker."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from patcher_chunk_inspector import PatcherChunkError, parse_chunk_stream


def chunk(chunk_id, payload=b""):
    return struct.pack("<iii", chunk_id, len(payload), 0) + payload


class PatcherChunkInspectorTests(unittest.TestCase):
    def test_reads_nested_container_and_opaque_leaf(self):
        leaf = chunk(5001, "Fruity Parametric EQ 2".encode("utf-16le") + bytes(2))
        nested = chunk(0, chunk(100, b"node record") + leaf)
        tree = parse_chunk_stream(nested)
        self.assertEqual(tree[0]["id"], 0)
        self.assertEqual([x["id"] for x in tree[0]["children"]], [100, 5001])
        self.assertIn("Fruity Parametric EQ 2", tree[0]["children"][1]["text_hints"])

    def test_empty_stream(self):
        self.assertEqual(parse_chunk_stream(b""), [])

    def test_rejects_short_header(self):
        with self.assertRaises(PatcherChunkError):
            parse_chunk_stream(bytes(11))

    def test_rejects_negative_chunk_id(self):
        with self.assertRaises(PatcherChunkError):
            parse_chunk_stream(struct.pack("<iii", -1, 0, 0))

    def test_rejects_negative_size(self):
        with self.assertRaises(PatcherChunkError):
            parse_chunk_stream(struct.pack("<iii", 4, -1, 0))

    def test_rejects_nonzero_reserved_field(self):
        with self.assertRaises(PatcherChunkError):
            parse_chunk_stream(struct.pack("<iii", 4, 0, 1))

    def test_rejects_payload_overrun(self):
        with self.assertRaises(PatcherChunkError):
            parse_chunk_stream(struct.pack("<iii", 4, 10, 0) + b"short")

    def test_rejects_recursion_limit(self):
        nested = chunk(0, chunk(0, chunk(0, chunk(1, b"x"))))
        with self.assertRaises(PatcherChunkError):
            parse_chunk_stream(nested, max_depth=1)

    def test_rejects_chunk_count_limit(self):
        with self.assertRaises(PatcherChunkError):
            parse_chunk_stream(chunk(1) + chunk(2), max_chunks=1)


if __name__ == "__main__":
    unittest.main()
