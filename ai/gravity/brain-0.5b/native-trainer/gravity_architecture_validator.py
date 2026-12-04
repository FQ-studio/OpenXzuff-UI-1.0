#!/usr/bin/env python3
"""Validate Gravity Brain 0.5B tensor metadata against model_config.json.
Standard-library only. This validates metadata, not tensor payloads or training.
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CONFIG = ROOT / "model_config.json"

def expected_tensors(cfg):
    h = cfg["hidden_size"]
    kv = cfg["num_key_value_heads"] * cfg["head_dim"]
    f = cfg["intermediate_size"]
    v = cfg["vocab_size"]
    layers = cfg["num_hidden_layers"]
    expected = {"token_embedding.weight": [v, h]}
    for i in range(layers):
        p = f"layers.{i}."
        expected[p + "attention.q_proj.weight"] = [h, h]
        expected[p + "attention.k_proj.weight"] = [kv, h]
        expected[p + "attention.v_proj.weight"] = [kv, h]
        expected[p + "attention.o_proj.weight"] = [h, h]
        expected[p + "mlp.gate_proj.weight"] = [f, h]
        expected[p + "mlp.up_proj.weight"] = [f, h]
        expected[p + "mlp.down_proj.weight"] = [h, f]
        expected[p + "input_norm.weight"] = [h]
        expected[p + "post_attention_norm.weight"] = [h]
    expected["final_norm.weight"] = [h]
    return expected

def validate(manifest, cfg):
    errors = []
    if manifest.get("format") != "GRAVGNB1" or manifest.get("version") != 2:
        errors.append("manifest must declare GRAVGNB1 version 2")
    if manifest.get("architecture") != cfg["architecture"]:
        errors.append("architecture identifier mismatch")
    if manifest.get("dtype") != "fp32":
        errors.append("metadata validator currently expects dtype=fp32")
    if manifest.get("tie_word_embeddings") is not True:
        errors.append("tie_word_embeddings must be true")
    tensors = manifest.get("tensors")
    if not isinstance(tensors, list):
        return errors + ["tensors must be a list"]
    wanted = expected_tensors(cfg)
    seen = {}
    for item in tensors:
        if not isinstance(item, dict) or not isinstance(item.get("name"), str):
            errors.append("each tensor entry needs a string name")
            continue
        name = item["name"]
        shape = item.get("shape")
        if name in seen:
            errors.append(f"duplicate tensor name: {name}")
            continue
        seen[name] = shape
        if not isinstance(shape, list) or not shape or any(type(d) is not int or d <= 0 for d in shape):
            errors.append(f"invalid shape for {name}")
    for name, shape in wanted.items():
        if name not in seen:
            errors.append(f"missing tensor: {name}")
        elif seen[name] != shape:
            errors.append(f"shape mismatch: {name}: expected {shape}, got {seen[name]}")
    for name in seen:
        if name not in wanted:
            errors.append(f"unexpected tensor: {name}")
    declared = manifest.get("parameter_count")
    calculated = sum(__import__("math").prod(shape) for shape in wanted.values())
    if calculated != cfg["parameter_count_expected"]:
        errors.append(f"internal expected parameter count mismatch: {calculated}")
    if declared != calculated:
        errors.append(f"parameter_count mismatch: expected {calculated}, got {declared}")
    if len(tensors) != len(wanted):
        errors.append(f"tensor count mismatch: expected {len(wanted)}, got {len(tensors)}")
    return errors

def main():
    if len(sys.argv) != 2:
        print("usage: python3 gravity_architecture_validator.py ARCHITECTURE_MANIFEST.json")
        return 2
    try:
        cfg = json.loads(CONFIG.read_text())
        manifest = json.loads(Path(sys.argv[1]).read_text())
    except Exception as exc:
        print(f"ARCH_MANIFEST_READ=FAIL: {exc}")
        return 2
    errors = validate(manifest, cfg)
    if errors:
        for error in errors:
            print("ARCH_ERROR=" + error)
        print("GRAVITY_ARCHITECTURE_VALIDATION=FAIL")
        return 1
    print("ARCHITECTURE=gravity_decoder_gqa_v1")
    print("LAYERS=18")
    print("TENSORS=164")
    print("PARAMETERS=503373312")
    print("GQA_SHAPES=PASS")
    print("SWIGLU_SHAPES=PASS")
    print("NORMS=PASS")
    print("TIED_EMBEDDINGS=PASS")
    print("GRAVITY_ARCHITECTURE_VALIDATION=PASS")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
