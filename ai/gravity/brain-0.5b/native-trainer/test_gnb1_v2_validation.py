#!/usr/bin/env python3
"""Synthetic regression tests for the experimental GRAVGNB1 v2 inspector."""
import math
import struct
import subprocess
import sys
from pathlib import Path

INSPECTOR = Path(sys.argv[1] if len(sys.argv) > 1 else "./gravity_gnb_v2_inspect")
OUT = Path("gnb1_v2_validation_fixtures")
OUT.mkdir(exist_ok=True)

def fnv1a64(data):
    value = 14695981039346656037
    for byte in data:
        value = ((value ^ byte) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return value

def make_gnb(tensors, overlap=False):
    # Each tensor: (name bytes, raw FP32 bytes, shape tuple)
    table_bytes = 64 * len(tensors) + sum(len(n) for n, _, _ in tensors)
    offsets, data = [], bytearray()
    for name, raw, shape in tensors:
        if not name or len(name) > 255 or not raw or len(raw) % 4:
            raise ValueError("invalid tensor fixture")
        offsets.append(table_bytes + len(data))
        data.extend(raw)
    table = bytearray()
    for i, (name, raw, shape) in enumerate(tensors):
        if not 1 <= len(shape) <= 4:
            raise ValueError("rank must be 1..4")
        dims = tuple(shape) + (0,) * (4 - len(shape))
        offset = offsets[i]
        if overlap and i == 1:
            offset = offsets[0]
        table.extend(struct.pack("<HHIQQQ4Q", len(name), 1, len(shape),
                                 len(raw) // 4, offset, len(raw), *dims))
        table.extend(name)
    payload = bytes(table + data)
    manifest = b'{"format":"GRAVGNB1","version":2,"test":true}'
    header = struct.pack("<8sIIQQQQ", b"GRAVGNB1", 2, 48,
                         len(manifest), len(tensors), len(payload), fnv1a64(payload))
    return header + manifest + payload

def write(name, data):
    path = OUT / name
    path.write_bytes(data)
    return path

a = struct.pack("<6f", 1.0, 2.0, 3.0, 4.0, 5.0, 6.0)
b = struct.pack("<2f", 0.25, -0.5)
valid = make_gnb([(b"embedding.weight", a, (2, 3)),
                  (b"layer.norm", b, (2,))])
write("valid.gnb", valid)
bad_checksum = bytearray(valid)
bad_checksum[-1] ^= 1
write("corrupt_checksum.gnb", bad_checksum)
write("truncated.gnb", valid[:-8])
write("overlapping_tensors.gnb",
      make_gnb([(b"tensor.a", a, (2, 3)), (b"tensor.b", b, (2,))], overlap=True))
write("duplicate_names.gnb",
      make_gnb([(b"duplicate", a, (2, 3)), (b"duplicate", b, (2,))]))
write("shape_product_mismatch.gnb",
      make_gnb([(b"bad.shape", a, (2, 2))]))
write("zero_dimension.gnb",
      make_gnb([(b"bad.zero", a, (2, 0, 3))]))
write("nan_value.gnb",
      make_gnb([(b"tensor.nan", struct.pack("<f", math.nan), (1,))]))
write("infinity_value.gnb",
      make_gnb([(b"tensor.inf", struct.pack("<f", math.inf), (1,))]))

tests = [
    ("valid.gnb", 0, "GNB_SHAPES_VALID=PASS"),
    ("corrupt_checksum.gnb", 9, "GNB_CHECKSUM=FAIL"),
    ("truncated.gnb", 6, "GNB_BOUNDS=FAIL"),
    ("overlapping_tensors.gnb", 15, "GNB_TENSOR_OVERLAP=FAIL"),
    ("duplicate_names.gnb", 12, "GNB_TENSOR_NAME=FAIL"),
    ("shape_product_mismatch.gnb", 18, "GNB_SHAPE_PRODUCT=FAIL"),
    ("zero_dimension.gnb", 17, "GNB_SHAPE=FAIL"),
    ("nan_value.gnb", 16, "GNB_FP32_FINITE=FAIL"),
    ("infinity_value.gnb", 16, "GNB_FP32_FINITE=FAIL"),
]
failed = []
for filename, expected_code, marker in tests:
    result = subprocess.run([str(INSPECTOR.resolve()), str((OUT / filename).resolve())],
                            text=True, capture_output=True)
    output = result.stdout + result.stderr
    passed = result.returncode == expected_code and marker in output
    print(f"{filename}: {'PASS' if passed else 'FAIL'}")
    if not passed:
        print(f"  expected exit={expected_code}, marker={marker}")
        print(f"  actual exit={result.returncode}, output={output.strip()}")
        failed.append(filename)
print(f"GNB1_V2_VALIDATION_TESTS={len(tests)-len(failed)}/{len(tests)}")
if failed:
    print("GNB1_V2_VALIDATION_SUITE=FAIL")
    sys.exit(1)
print("GNB1_V2_VALIDATION_SUITE=PASS")
