#!/usr/bin/env python3
"""Run the pinned Steinberg SDK validator against the isolated multi-bus probe."""
from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-root", required=True, type=Path)
    args = parser.parse_args()
    root = args.build_root.resolve()

    validators = sorted(root.rglob("validator.exe"))
    if not validators:
        validators = sorted(root.rglob("validator"))
    bundles = sorted(
        path for path in root.rglob("*.vst3")
        if path.is_dir() and "MBP_VST3_MultiBus_Probe" in path.name
    )
    if not validators:
        print("Steinberg SDK validator executable was not built.", file=sys.stderr)
        return 2
    if not bundles:
        print("Native multi-bus probe VST3 bundle was not built.", file=sys.stderr)
        return 2

    validator = validators[0]
    bundle = bundles[0]
    print(f"Validator: {validator}")
    print(f"Probe bundle: {bundle}")
    result = subprocess.run(
        [str(validator), str(bundle)],
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        errors="replace",
        check=False,
    )
    log = root / "MBP_VST3_MultiBus_Probe_validation.log"
    log.write_text(result.stdout, encoding="utf-8")
    print(result.stdout)
    if result.returncode != 0:
        print(f"Steinberg validator failed with exit code {result.returncode}.", file=sys.stderr)
        return result.returncode or 1
    print("Steinberg SDK validator passed for the 21-output probe.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
