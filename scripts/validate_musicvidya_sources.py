#!/usr/bin/env python3
"""Validate provenance metadata and research boundaries in Music Vidya datasets.

This checks citation metadata, not the truth of every cultural/music claim.
It deliberately fails closed when a dataset lacks source scope or research-gap notes.
"""
from __future__ import annotations
import argparse
import datetime as dt
import json
from pathlib import Path
from urllib.parse import urlparse

DEFAULT_ROOT = Path(__file__).resolve().parents[1]
DATASETS = (
    "hindi_music_curriculum.json",
    "odia_music_curriculum.json",
    "sambalpuri_music_curriculum.json",
)

def validate_dataset(path: Path) -> list[str]:
    errors: list[str] = []
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, json.JSONDecodeError) as exc:
        return [f"{path.name}: cannot read valid UTF-8 JSON: {exc}"]
    for field in ("dataset_id", "language", "version", "status"):
        if not isinstance(data.get(field), str) or not data[field].strip():
            errors.append(f"{path.name}: missing non-empty {field}")
    sources = data.get("sources")
    if not isinstance(sources, list) or not sources:
        errors.append(f"{path.name}: at least one source record is required")
        sources = []
    seen: set[str] = set()
    for index, source in enumerate(sources):
        prefix = f"{path.name}: sources[{index}]"
        if not isinstance(source, dict):
            errors.append(f"{prefix} must be an object")
            continue
        for field in ("title", "publisher_or_author", "claim_scope", "accessed_on"):
            if not isinstance(source.get(field), str) or not source[field].strip():
                errors.append(f"{prefix}: missing {field}")
        url = source.get("url", "")
        parsed = urlparse(url if isinstance(url, str) else "")
        if parsed.scheme != "https" or not parsed.netloc:
            errors.append(f"{prefix}: URL must be an absolute HTTPS URL")
        if url in seen:
            errors.append(f"{prefix}: duplicate source URL")
        seen.add(url)
        date = source.get("accessed_on", "")
        try:
            dt.date.fromisoformat(date)
        except (TypeError, ValueError):
            errors.append(f"{prefix}: accessed_on must be YYYY-MM-DD")
    if data.get("language") == "Sambalpuri":
        gaps = data.get("research_gaps")
        if not isinstance(gaps, list) or not gaps:
            errors.append(f"{path.name}: Sambalpuri research_gaps must remain explicit")
        if "FOUNDATION_RESEARCH_EXPANSION_REQUIRED" not in data.get("status", ""):
            errors.append(f"{path.name}: Sambalpuri dataset must not claim completed research")
    return errors

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=DEFAULT_ROOT)
    args = parser.parse_args()
    folder = args.root / "Source" / "Data" / "MusicVidya"
    errors: list[str] = []
    for name in DATASETS:
        errors.extend(validate_dataset(folder / name))
    if errors:
        print("Music Vidya provenance validation FAILED:")
        print("\n".join(f"- {error}" for error in errors))
        return 1
    print(f"Music Vidya provenance metadata valid: {len(DATASETS)} datasets.")
    print("Boundary: metadata validation is not independent verification of tradition-specific claims.")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
