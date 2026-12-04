#!/usr/bin/env python3
"""Generate the canonical Gravity Brain GNB1 v2 architecture manifest (metadata only)."""
import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from gravity_architecture_validator import expected_tensors

def build_manifest(config_path=None):
    config_path = config_path or (HERE.parent / "model_config.json")
    cfg = json.loads(Path(config_path).read_text(encoding="utf-8"))
    tensors_map = expected_tensors(cfg)
    tensors = [{"name": name, "shape": shape}
               for name, shape in tensors_map.items()]
    return {
        "format": "GRAVGNB1",
        "version": 2,
        "architecture": cfg["architecture"],
        "dtype": "fp32",
        "tie_word_embeddings": cfg["tie_word_embeddings"],
        "parameter_count": sum(math.prod(item["shape"]) for item in tensors),
        "tensor_count": len(tensors),
        "tensors": tensors,
    }

def main():
    if len(sys.argv) != 2:
        print("usage: python3 gravity_gnb_v2_manifest.py OUTPUT.json")
        return 2
    try:
        manifest = build_manifest()
        output = Path(sys.argv[1])
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(manifest, indent=2) + "\\n", encoding="utf-8")
        print("MANIFEST_TENSORS=" + str(manifest["tensor_count"]))
        print("MANIFEST_PARAMETERS=" + str(manifest["parameter_count"]))
        print("GNB_V2_MANIFEST=PASS")
        print("OUTPUT=" + str(output))
        return 0
    except Exception as exc:
        print("GNB_V2_MANIFEST=FAIL: " + str(exc))
        return 1

if __name__ == "__main__":
    raise SystemExit(main())
