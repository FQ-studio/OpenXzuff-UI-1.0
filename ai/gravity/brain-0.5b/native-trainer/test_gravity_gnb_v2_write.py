#!/usr/bin/env python3
"""Small synthetic tests for the streaming GNB1 v2 checkpoint writer."""
import json
import math
import struct
import subprocess
import tempfile
from pathlib import Path

from gravity_gnb_v2_write import write_checkpoint, HEADER
from gravity_gnb_architecture_check import validate_file

CFG = {
    "architecture": "gravity_decoder_gqa_v1",
    "hidden_size": 2, "num_key_value_heads": 1, "head_dim": 1,
    "intermediate_size": 3, "vocab_size": 4, "num_hidden_layers": 1,
    "parameter_count_expected": 0,
}

def make_shapes():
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

def fnv1a(data):
    value = 14695981039346656037
    for byte in data:
        value ^= byte
        value = (value * 1099511628211) & 0xffffffffffffffff
    return value

def run():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        tensor_dir = root / "tensors"
        tensor_dir.mkdir()
        shapes = make_shapes()
        CFG["parameter_count_expected"] = sum(math.prod(s) for s in shapes.values())
        manifest = {
            "format": "GRAVGNB1", "version": 2,
            "architecture": CFG["architecture"], "dtype": "fp32",
            "tie_word_embeddings": True,
            "parameter_count": CFG["parameter_count_expected"],
            "tensor_count": len(shapes),
            "tensors": [{"name": n, "shape": s} for n, s in shapes.items()],
        }
        manifest_path = root / "manifest.json"
        manifest_path.write_text(json.dumps(manifest), encoding="utf-8")
        for name, shape in shapes.items():
            (tensor_dir / (name + ".f32")).write_bytes(
                struct.pack("<" + "f" * math.prod(shape), *([0.25] * math.prod(shape)))
            )
        cfg_path = root / "config.json"
        cfg_path.write_text(json.dumps(CFG), encoding="utf-8")
        output = root / "synthetic.gnb"
        write_checkpoint(manifest_path, tensor_dir, output, cfg_path)
        errors = validate_file(output, CFG)
        header = HEADER.unpack(output.read_bytes()[:HEADER.size])
        checksum_ok = header[-1] == fnv1a(output.read_bytes()[HEADER.size + header[3]:])
        print("writer_output_crosscheck: " + ("PASS" if not errors else "FAIL"))
        print("writer_payload_checksum: " + ("PASS" if checksum_ok else "FAIL"))
        if errors:
            print("  crosscheck errors:", errors)
        if errors or not checksum_ok:
            raise SystemExit(1)
        source = Path(__file__).with_name("gravity_gnb_v2_inspect.cpp")
        inspector = root / "gravity_gnb_v2_inspect"
        build = subprocess.run(
            ["g++", "-std=c++20", "-O2", str(source), "-o", str(inspector)],
            capture_output=True, text=True
        )
        if build.returncode != 0:
            print("  inspector build error:", build.stderr)
            raise SystemExit(1)
        inspected = subprocess.run(
            [str(inspector), str(output)], capture_output=True, text=True
        )
        cpp_ok = inspected.returncode == 0 and "GNB_CONTAINER_INSPECT=PASS" in inspected.stdout
        print("cpp_inspector_accepts_writer_output: " + ("PASS" if cpp_ok else "FAIL"))
        if not cpp_ok:
            print("  inspector stdout:", inspected.stdout)
            print("  inspector stderr:", inspected.stderr)
            raise SystemExit(1)
        bad_file = tensor_dir / "final_norm.weight.f32"
        bad_file.write_bytes(struct.pack("<ff", float("nan"), 0.25))
        try:
            write_checkpoint(manifest_path, tensor_dir, root / "bad.gnb", cfg_path)
            rejected = False
        except ValueError:
            rejected = True
        print("writer_rejects_nonfinite_fp32: " + ("PASS" if rejected else "FAIL"))
        if not rejected:
            raise SystemExit(1)
        print("GRAVITY_GNB_V2_WRITER_TESTS=4/4")
        print("GRAVITY_GNB_V2_WRITER_TEST_SUITE=PASS")

if __name__ == "__main__":
    run()
