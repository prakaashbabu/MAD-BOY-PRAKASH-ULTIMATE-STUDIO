#!/usr/bin/env python3
"""Synthetic tests for logical Patcher manifest expansion."""
import unittest
from pathlib import Path
import sys
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from patcher_manifest_generator import generate_manifest, render_dot

class ManifestGeneratorTests(unittest.TestCase):
    def test_default_eight_slot_manifest(self):
        data = generate_manifest()
        instruments = [n for n in data["nodes"] if n.get("role") == "instrument_slot"]
        self.assertEqual(len(instruments), 8)
        self.assertEqual(len(data["links"]), 16)
        self.assertEqual(data["status"], "logical_blueprint_not_a_native_fst_preset")
    def test_expands_to_sixteen_slots(self):
        data = generate_manifest(16)
        instruments = [n for n in data["nodes"] if n.get("role") == "instrument_slot"]
        self.assertEqual([n["slot"] for n in instruments], list(range(1, 17)))
        self.assertEqual([n["midi_channel"] for n in instruments], list(range(1, 17)))
        self.assertEqual(len(data["links"]), 32)
    def test_custom_names_are_preserved(self):
        data = generate_manifest(3, ["Low Bass", "Odia Flute", "Tabla"])
        instruments = [n for n in data["nodes"] if n.get("role") == "instrument_slot"]
        self.assertEqual([n["track_label"] for n in instruments], ["Low Bass", "Odia Flute", "Tabla"])
        self.assertEqual([n["track_id"] for n in instruments], ["low_bass", "odia_flute", "tabla"])
    def test_dot_contains_all_nodes_and_connections(self):
        dot = render_dot(generate_manifest(2))
        self.assertIn("instrument_1", dot)
        self.assertIn("Event / ch 2", dot)
        self.assertIn("Audio / sum", dot)
    def test_rejects_invalid_counts(self):
        for count in (0, 17, -1, True, 1.5):
            with self.subTest(count=count), self.assertRaises(ValueError):
                generate_manifest(count)
    def test_rejects_duplicate_names(self):
        with self.assertRaises(ValueError):
            generate_manifest(2, ["Tabla", "Tabla"])
    def test_rejects_too_many_names(self):
        with self.assertRaises(ValueError):
            generate_manifest(1, ["A", "B"])

if __name__ == "__main__":
    unittest.main()
