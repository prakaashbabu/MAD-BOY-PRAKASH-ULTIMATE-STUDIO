#!/usr/bin/env python3
"""Synthetic safety tests for the native Patcher 64-bit chunk walker."""
import struct,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"scripts"))
from patcher_chunk_inspector import PatcherChunkError,parse_chunk_stream

def chunk(cid,payload=b""):
    return struct.pack("<IQ",cid,len(payload))+payload

class PatcherChunkInspectorTests(unittest.TestCase):
    def test_reads_nested_container_and_opaque_leaf(self):
        leaf=chunk(5008,"Fruity Parametric EQ 2".encode("utf-16le"))
        nested=chunk(0,chunk(100,b"node record")+leaf)
        tree=parse_chunk_stream(nested)
        self.assertEqual(tree[0]["id"],0)
        self.assertEqual([x["id"] for x in tree[0]["children"]],[100,5008])
        self.assertIn("Fruity Parametric EQ 2",tree[0]["children"][1]["text_hints"])
    def test_empty_stream(self):
        self.assertEqual(parse_chunk_stream(b""),[])
    def test_rejects_short_header(self):
        with self.assertRaises(PatcherChunkError):parse_chunk_stream(bytes(11))
    def test_rejects_payload_overrun(self):
        with self.assertRaises(PatcherChunkError):parse_chunk_stream(struct.pack("<IQ",4,10)+b"short")
    def test_supports_64_bit_payload_length(self):
        payload=b"x"*300
        parsed=parse_chunk_stream(chunk(9,payload))
        self.assertEqual(parsed[0]["payload_size"],300)
    def test_rejects_recursion_limit(self):
        nested=chunk(0,chunk(0,chunk(0,chunk(1,b"x"))))
        with self.assertRaises(PatcherChunkError):parse_chunk_stream(nested,max_depth=1)
    def test_rejects_chunk_count_limit(self):
        with self.assertRaises(PatcherChunkError):parse_chunk_stream(chunk(1)+chunk(2),max_chunks=1)
if __name__=="__main__":unittest.main()
