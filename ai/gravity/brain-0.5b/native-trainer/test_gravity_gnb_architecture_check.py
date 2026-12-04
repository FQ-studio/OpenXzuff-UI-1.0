#!/usr/bin/env python3
"""Small synthetic binary tests for GNB1 v2 architecture cross-checking."""
import json
import struct
import tempfile
from pathlib import Path
from gravity_gnb_architecture_check import validate_file

HEADER = struct.Struct("<8sIIQQQQ")
RECORD = struct.Struct("<HHIQQQ4Q")

CFG = {
    "architecture": "gravity_decoder_gqa_v1",
    "hidden_size": 2,
    "num_key_value_heads": 1,
    "head_dim": 1,
    "intermediate_size": 3,
    "vocab_size": 4,
    "num_hidden_layers": 1,
    "parameter_count_expected": 0,
}

def expected():
    h, kv, ff, vocab = 2, 1, 3, 4
    result = {"token_embedding.weight": [vocab, h]}
    p = "layers.0."
    result[p+"attention.q_proj.weight"] = [h, h]
    result[p+"attention.k_proj.weight"] = [kv, h]
    result[p+"attention.v_proj.weight"] = [kv, h]
    result[p+"attention.o_proj.weight"] = [h, h]
    result[p+"mlp.gate_proj.weight"] = [ff, h]
    result[p+"mlp.up_proj.weight"] = [ff, h]
    result[p+"mlp.down_proj.weight"] = [h, ff]
    result[p+"input_norm.weight"] = [h]
    result[p+"post_attention_norm.weight"] = [h]
    result["final_norm.weight"] = [h]
    return result

def build(path, damage_record=False):
    shapes = expected()
    CFG["parameter_count_expected"] = sum(
        __import__("math").prod(shape) for shape in shapes.values())
    tensors = [{"name": name, "shape": shape} for name, shape in shapes.items()]
    manifest = {
        "format": "GRAVGNB1", "version": 2,
        "architecture": CFG["architecture"], "dtype": "fp32",
        "tie_word_embeddings": True,
        "parameter_count": CFG["parameter_count_expected"],
        "tensor_count": len(tensors), "tensors": tensors,
    }
    manifest_bytes = json.dumps(manifest, separators=(",", ":")).encode()
    table_bytes = sum(RECORD.size + len(t["name"].encode()) for t in tensors)
    data = bytearray()
    records = bytearray()
    for i, tensor in enumerate(tensors):
        name = tensor["name"].encode()
        shape = list(tensor["shape"])
        if damage_record and i == 0:
            shape = [1, 1]
        elements = 1
        for d in shape:
            elements *= d
        raw = struct.pack("<" + "f"*elements, *([0.0]*elements))
        offset = table_bytes + len(data)
        records.extend(RECORD.pack(len(name), 1, len(shape), elements,
                                   offset, len(raw), *(shape+[0]*(4-len(shape)))))
        records.extend(name)
        data.extend(raw)
    payload = bytes(records + data)
    header = HEADER.pack(b"GRAVGNB1", 2, HEADER.size, len(manifest_bytes),
                         len(tensors), len(payload), 0)
    path.write_bytes(header + manifest_bytes + payload)

with tempfile.TemporaryDirectory() as tmp:
    good = Path(tmp) / "valid.gnb"
    bad = Path(tmp) / "record_mismatch.gnb"
    build(good)
    build(bad, damage_record=True)
    good_errors = validate_file(good, CFG)
    bad_errors = validate_file(bad, CFG)
    print("valid_binary_manifest_and_records: " + ("PASS" if not good_errors else "FAIL"))
    print("binary_record_shape_mismatch: " + ("PASS" if bad_errors else "FAIL"))
    if good_errors:
        print("  valid errors:", good_errors)
    if not bad_errors:
        print("  mismatch unexpectedly accepted")
    if good_errors or not bad_errors:
        print("GRAVITY_GNB_ARCH_CROSSCHECK_TESTS=FAIL")
        raise SystemExit(1)
    print("GRAVITY_GNB_ARCH_CROSSCHECK_TESTS=2/2")
    print("GRAVITY_GNB_ARCH_CROSSCHECK_TEST_SUITE=PASS")
