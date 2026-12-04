#!/usr/bin/env python3
"""Regression tests for the canonical GNB1 v2 manifest generator."""
import json
import math
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from gravity_gnb_v2_manifest import build_manifest
from gravity_architecture_validator import validate

def main():
    config = HERE.parent / "model_config.json"
    cfg = json.loads(config.read_text(encoding="utf-8"))
    manifest = build_manifest(config)

    count_ok = manifest["tensor_count"] == 164 and len(manifest["tensors"]) == 164
    print("canonical_tensor_count_164: " + ("PASS" if count_ok else "FAIL"))

    params_ok = manifest["parameter_count"] == 503373312
    print("canonical_parameter_count: " + ("PASS" if params_ok else "FAIL"))

    validation_errors = validate(manifest, cfg)
    arch_ok = not validation_errors
    print("generated_manifest_architecture_valid: " + ("PASS" if arch_ok else "FAIL"))
    if validation_errors:
        print("  errors:", validation_errors[:10])

    with tempfile.TemporaryDirectory() as tmp:
        output = Path(tmp) / "manifest.json"
        result = subprocess.run(
            [sys.executable, str(HERE / "gravity_gnb_v2_manifest.py"), str(output)],
            capture_output=True, text=True
        )
        cli_ok = result.returncode == 0 and json.loads(output.read_text()) == manifest
        print("manifest_cli_roundtrip: " + ("PASS" if cli_ok else "FAIL"))
        if not cli_ok:
            print("  stdout:", result.stdout)
            print("  stderr:", result.stderr)

    if not (count_ok and params_ok and arch_ok and cli_ok):
        print("GRAVITY_GNB_V2_MANIFEST_TESTS=FAIL")
        raise SystemExit(1)
    print("GRAVITY_GNB_V2_MANIFEST_TESTS=4/4")
    print("GRAVITY_GNB_V2_MANIFEST_TEST_SUITE=PASS")

if __name__ == "__main__":
    main()
