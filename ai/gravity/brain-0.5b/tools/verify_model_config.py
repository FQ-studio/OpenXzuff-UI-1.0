#!/usr/bin/env python3
"""Dependency-free validator for the Gravity Brain 0.5B architecture spec."""
import json
from pathlib import Path

CONFIG = Path(__file__).resolve().parents[1] / "model_config.json"


def expected_parameters(c):
    h = int(c["hidden_size"])
    layers = int(c["num_hidden_layers"])
    heads = int(c["num_attention_heads"])
    kv_heads = int(c["num_key_value_heads"])
    intermediate = int(c["intermediate_size"])
    vocab = int(c["vocab_size"])
    head_dim = int(c["head_dim"])

    if h != heads * head_dim:
        raise ValueError("hidden_size must equal num_attention_heads * head_dim")
    if heads % kv_heads:
        raise ValueError("query head count must be divisible by key/value head count")
    kv_width = kv_heads * head_dim

    # Per block: Q/O projections + K/V projections + SwiGLU gate/up/down + 2 RMSNorms.
    block = (2 * h * h) + (2 * h * kv_width) + (3 * h * intermediate) + (2 * h)
    # Tied token embedding/output projection means only one vocabulary matrix.
    return layers * block + (vocab * h) + h


def main():
    c = json.loads(CONFIG.read_text(encoding="utf-8"))
    actual = expected_parameters(c)
    declared = int(c["parameter_count_expected"])
    if actual != declared:
        raise SystemExit(f"FAIL: expected parameter count {declared:,}, calculated {actual:,}")
    if not 450_000_000 <= actual <= 550_000_000:
        raise SystemExit(f"FAIL: {actual:,} is outside the 0.5B acceptance band")
    print(f"PASS: {c['model_name']} {c['model_version']}")
    print(f"Parameters: {actual:,} ({actual / 1_000_000:.3f}M)")
    print(f"Layers: {c['num_hidden_layers']} | width: {c['hidden_size']} | vocab: {c['vocab_size']}")
    print("Status: architecture verified; no trained checkpoint is implied.")


if __name__ == "__main__":
    main()
