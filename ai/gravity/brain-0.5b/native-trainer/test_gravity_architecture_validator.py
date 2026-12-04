#!/usr/bin/env python3
"""Synthetic tests for Gravity Brain architecture metadata validation."""
import copy
import importlib.util
import json
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
VALIDATOR = HERE / "gravity_architecture_validator.py"
spec = importlib.util.spec_from_file_location("gravity_arch_validator", VALIDATOR)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
cfg = json.loads((HERE.parent / "model_config.json").read_text())

def build_valid():
    tensors = [{"name": name, "shape": shape}
               for name, shape in module.expected_tensors(cfg).items()]
    return {
        "format": "GRAVGNB1",
        "version": 2,
        "architecture": cfg["architecture"],
        "dtype": "fp32",
        "tie_word_embeddings": True,
        "parameter_count": cfg["parameter_count_expected"],
        "tensors": tensors,
    }

def check(label, mutate, should_pass):
    manifest = build_valid()
    mutate(manifest)
    errors = module.validate(manifest, cfg)
    passed = (not errors) if should_pass else bool(errors)
    print(f"{label}: {'PASS' if passed else 'FAIL'}")
    if not passed:
        print("  errors:", errors)
    return passed

tests = [
    ("valid_18_layer_manifest", lambda m: None, True),
    ("missing_tensor", lambda m: m["tensors"].pop(), False),
    ("unexpected_tensor", lambda m: m["tensors"].append(
        {"name": "lm_head.weight", "shape": [32768, 1536]}), False),
    ("wrong_gqa_k_shape", lambda m: next(
        t for t in m["tensors"] if t["name"] == "layers.0.attention.k_proj.weight"
    ).update(shape=[1536, 1536]), False),
    ("wrong_swiglu_shape", lambda m: next(
        t for t in m["tensors"] if t["name"] == "layers.7.mlp.gate_proj.weight"
    ).update(shape=[1536, 4096]), False),
    ("wrong_norm_shape", lambda m: next(
        t for t in m["tensors"] if t["name"] == "final_norm.weight"
    ).update(shape=[1535]), False),
    ("tied_embedding_disabled", lambda m: m.update(tie_word_embeddings=False), False),
    ("wrong_parameter_count", lambda m: m.update(parameter_count=503373311), False),
    ("duplicate_tensor_name", lambda m: m["tensors"].append(
        copy.deepcopy(m["tensors"][0])), False),
]
failed = 0
for label, mutate, should_pass in tests:
    if not check(label, mutate, should_pass):
        failed += 1
print(f"GRAVITY_ARCHITECTURE_TESTS={len(tests)-failed}/{len(tests)}")
if failed:
    print("GRAVITY_ARCHITECTURE_TEST_SUITE=FAIL")
    sys.exit(1)
print("GRAVITY_ARCHITECTURE_TEST_SUITE=PASS")
