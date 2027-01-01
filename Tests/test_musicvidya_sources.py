import json
import tempfile
import unittest
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from validate_musicvidya_sources import DATASETS, validate_dataset

class MusicVidyaProvenanceTests(unittest.TestCase):
    def test_all_bundled_datasets_have_scoped_https_sources(self):
        folder = ROOT / "Source" / "Data" / "MusicVidya"
        for name in DATASETS:
            with self.subTest(dataset=name):
                self.assertEqual(validate_dataset(folder / name), [])

    def test_rejects_http_and_missing_claim_scope(self):
        payload = {
            "dataset_id": "test", "language": "Hindi", "version": "1", "status": "FOUNDATION",
            "sources": [{
                "title": "Example", "publisher_or_author": "Publisher",
                "url": "http://example.org/source", "accessed_on": "2027-01-01"
            }]
        }
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "dataset.json"
            path.write_text(json.dumps(payload), encoding="utf-8")
            errors = validate_dataset(path)
        self.assertTrue(any("HTTPS" in error for error in errors))
        self.assertTrue(any("claim_scope" in error for error in errors))

    def test_sambalpuri_must_keep_research_gaps_and_foundation_status(self):
        payload = {
            "dataset_id": "test", "language": "Sambalpuri", "version": "1",
            "status": "COMPLETE", "sources": [], "research_gaps": []
        }
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "sambalpuri.json"
            path.write_text(json.dumps(payload), encoding="utf-8")
            errors = validate_dataset(path)
        self.assertTrue(any("research_gaps" in error for error in errors))
        self.assertTrue(any("must not claim completed research" in error for error in errors))

if __name__ == "__main__":
    unittest.main()
