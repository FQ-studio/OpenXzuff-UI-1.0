#!/usr/bin/env python3
"""Synthetic regression suite for the experimental GRAVGNB1 inspector."""
import math
import struct
import subprocess
import sys
from pathlib import Path

INSPECTOR = Path(sys.argv[1] if len(sys.argv) > 1 else "./gravity_gnb_inspect")
OUT = Path("gnb1_validation_fixtures")
OUT.mkdir(exist_ok=True)

def fnv1a64(data: bytes) -> int:
    value = 14695981039346656037
    for byte in data:
        value ^= byte
        value = (value * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return value

def make_gnb(tensors, overlap=False):
    # Each tensor: (name: bytes, raw_fp32_bytes: bytes)
    record_bytes = 32
    names_bytes = sum(len(name) for name, _ in tensors)
    table_bytes = record_bytes * len(tensors) + names_bytes
    records = []
    names = bytearray()
    data = bytearray()
    offsets = []

    for name, raw in tensors:
        if len(raw) == 0 or len(raw) % 4:
            raise ValueError("tensor data must contain one or more FP32 values")
        offsets.append(table_bytes + len(data))
        records.append((name, raw))

    for index, (name, raw) in enumerate(records):
        offset = offsets[index]
        if overlap and index == 1:
            offset = offsets[0]
        names.extend(name)
        # name_bytes, dtype=FP32, rank=1, elements, payload_offset, payload_bytes
        # Record bytes and names are emitted in the same order below.
        records[index] = (name, raw, offset)

    table = bytearray()
    for name, raw, offset in records:
        table.extend(struct.pack("<HHIQQQ", len(name), 1, 1,
                                 len(raw) // 4, offset, len(raw)))
        table.extend(name)
        data.extend(raw)

    payload = bytes(table + data)
    manifest = b'{"format":"GRAVGNB1","test":true}'
    header = struct.pack("<8sIIQQQQ", b"GRAVGNB1", 1, 48,
                         len(manifest), len(tensors), len(payload),
                         fnv1a64(payload))
    return header + manifest + payload

def write(name, data):
    path = OUT / name
    path.write_bytes(data)
    return path

finite_a = struct.pack("<2f", 1.25, -2.5)
finite_b = struct.pack("<1f", 3.0)
valid = make_gnb([(b"layer.weight", finite_a), (b"layer.bias", finite_b)])
write("valid.gnb", valid)

corrupt = bytearray(valid)
corrupt[-1] ^= 0x01
write("corrupt_checksum.gnb", corrupt)
write("truncated.gnb", valid[:-8])
write("overlapping_tensors.gnb",
      make_gnb([(b"tensor.a", finite_a), (b"tensor.b", finite_b)], overlap=True))
write("duplicate_names.gnb",
      make_gnb([(b"duplicate", finite_a), (b"duplicate", finite_b)]))
write("nan_value.gnb",
      make_gnb([(b"tensor.nan", struct.pack("<f", math.nan))]))
write("infinity_value.gnb",
      make_gnb([(b"tensor.inf", struct.pack("<f", math.inf))]))

tests = [
    ("valid.gnb", 0, "GNB_CONTAINER_INSPECT=PASS"),
    ("corrupt_checksum.gnb", 9, "GNB_CHECKSUM=FAIL"),
    ("truncated.gnb", 6, "GNB_BOUNDS=FAIL"),
    ("overlapping_tensors.gnb", 15, "GNB_TENSOR_OVERLAP=FAIL"),
    ("duplicate_names.gnb", 12, "GNB_TENSOR_NAME=FAIL"),
    ("nan_value.gnb", 16, "GNB_FP32_FINITE=FAIL"),
    ("infinity_value.gnb", 16, "GNB_FP32_FINITE=FAIL"),
]

failed = []
for filename, expected_code, expected_marker in tests:
    result = subprocess.run([str(INSPECTOR.resolve()), str((OUT / filename).resolve())],
                            text=True, capture_output=True)
    output = result.stdout + result.stderr
    passed = result.returncode == expected_code and expected_marker in output
    print(f"{filename}: {'PASS' if passed else 'FAIL'}")
    if not passed:
        print(f"  expected exit={expected_code}, marker={expected_marker}")
        print(f"  actual exit={result.returncode}, output={output.strip()}")
        failed.append(filename)

print(f"GNB1_VALIDATION_TESTS={len(tests) - len(failed)}/{len(tests)}")
if failed:
    print("GNB1_VALIDATION_SUITE=FAIL")
    sys.exit(1)
print("GNB1_VALIDATION_SUITE=PASS")
