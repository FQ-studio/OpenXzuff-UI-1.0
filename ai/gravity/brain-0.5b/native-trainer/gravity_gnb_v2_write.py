#!/usr/bin/env python3
"""Stream FP32 tensor files into an experimental GNB1 v2 checkpoint.

Input tensor files are little-endian raw FP32 and are named
<TENSOR_NAME>.f32 inside TENSOR_DIR. This tool packs supplied weights; it
does not train, initialize, or invent model parameters.
"""
import json
import math
import os
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from gravity_architecture_validator import validate as validate_architecture

HEADER = struct.Struct("<8sIIQQQQ")
RECORD = struct.Struct("<HHIQQQ4Q")
MAX_MANIFEST = 16 * 1024 * 1024
MAX_TENSORS = 100_000
CHUNK_BYTES = 1024 * 1024

def fnv1a_update(value, data):
    for byte in data:
        value ^= byte
        value = (value * 1099511628211) & 0xffffffffffffffff
    return value

def load_inputs(manifest_path, tensor_dir, cfg_path):
    cfg = json.loads(Path(cfg_path).read_text(encoding="utf-8"))
    manifest = json.loads(Path(manifest_path).read_text(encoding="utf-8"))
    errors = validate_architecture(manifest, cfg)
    if errors:
        raise ValueError("architecture manifest rejected: " + "; ".join(errors[:8]))
    tensors = manifest["tensors"]
    if len(tensors) > MAX_TENSORS:
        raise ValueError("tensor count exceeds safety limit")
    manifest = dict(manifest)
    manifest["tensor_count"] = len(tensors)
    manifest_bytes = json.dumps(
        manifest, ensure_ascii=False, separators=(",", ":"), sort_keys=True
    ).encode("utf-8")
    if len(manifest_bytes) > MAX_MANIFEST:
        raise ValueError("manifest exceeds 16 MiB")
    root = Path(tensor_dir)
    entries = []
    table_bytes = 0
    data_bytes = 0
    for item in tensors:
        name = item["name"]
        name_bytes = name.encode("utf-8")
        if not name_bytes or len(name_bytes) > 255 or b"\x00" in name_bytes:
            raise ValueError("invalid tensor name: " + name)
        shape = item["shape"]
        elements = math.prod(shape)
        nbytes = elements * 4
        source = root / (name + ".f32")
        if not source.is_file():
            raise ValueError("missing FP32 tensor file: " + str(source))
        actual = source.stat().st_size
        if actual != nbytes:
            raise ValueError(f"{name}: expected {nbytes} bytes, found {actual}")
        entries.append((name, name_bytes, shape, elements, nbytes, source))
        table_bytes += RECORD.size + len(name_bytes)
        data_bytes += nbytes
    if table_bytes + data_bytes > 0xffffffffffffffff:
        raise ValueError("payload size overflows u64")
    return manifest_bytes, entries, table_bytes + data_bytes

def write_checkpoint(manifest_path, tensor_dir, output_path, cfg_path=None):
    cfg_path = cfg_path or (HERE.parent / "model_config.json")
    manifest_bytes, entries, payload_bytes = load_inputs(
        manifest_path, tensor_dir, cfg_path
    )
    output = Path(output_path)
    output.parent.mkdir(parents=True, exist_ok=True)
    fd, temp_name = tempfile.mkstemp(prefix=output.name + ".", suffix=".tmp",
                                     dir=str(output.parent))
    checksum = 14695981039346656037
    try:
        with os.fdopen(fd, "w+b") as out:
            out.write(b"\x00" * HEADER.size)
            out.write(manifest_bytes)
            offset = sum(RECORD.size + len(e[1]) for e in entries)
            for name, name_bytes, shape, elements, nbytes, source in entries:
                dims = list(shape) + [0] * (4 - len(shape))
                record = RECORD.pack(len(name_bytes), 1, len(shape), elements,
                                     offset, nbytes, *dims)
                out.write(record)
                out.write(name_bytes)
                checksum = fnv1a_update(checksum, record)
                checksum = fnv1a_update(checksum, name_bytes)
                offset += nbytes
            copied = 0
            for name, name_bytes, shape, elements, nbytes, source in entries:
                remaining = nbytes
                with source.open("rb") as tensor_file:
                    while remaining:
                        chunk = tensor_file.read(min(CHUNK_BYTES, remaining))
                        if not chunk or len(chunk) % 4:
                            raise ValueError("truncated or misaligned FP32 data: " + name)
                        for (value,) in struct.iter_unpack("<f", chunk):
                            if not math.isfinite(value):
                                raise ValueError("non-finite FP32 value in " + name)
                        out.write(chunk)
                        checksum = fnv1a_update(checksum, chunk)
                        remaining -= len(chunk)
                        copied += len(chunk)
                    if tensor_file.read(1):
                        raise ValueError("tensor file changed during write: " + name)
            if copied + sum(RECORD.size + len(e[1]) for e in entries) != payload_bytes:
                raise ValueError("internal payload byte count mismatch")
            header = HEADER.pack(b"GRAVGNB1", 2, HEADER.size,
                                 len(manifest_bytes), len(entries),
                                 payload_bytes, checksum)
            out.seek(0)
            out.write(header)
            out.flush()
            os.fsync(out.fileno())
        os.replace(temp_name, output)
    except Exception:
        try:
            os.unlink(temp_name)
        except FileNotFoundError:
            pass
        raise
    print("GNB_FORMAT=GRAVGNB1")
    print("GNB_VERSION=2")
    print("GNB_TENSORS=" + str(len(entries)))
    print("GNB_PAYLOAD_BYTES=" + str(payload_bytes))
    print("GNB_CHECKSUM_FNV1A64=" + format(checksum, "016x"))
    print("GNB_WRITE=PASS")
    print("OUTPUT=" + str(output))
    return 0

def main():
    if len(sys.argv) != 4:
        print("usage: python3 gravity_gnb_v2_write.py MANIFEST.json TENSOR_DIR OUTPUT.gnb")
        return 2
    try:
        return write_checkpoint(sys.argv[1], sys.argv[2], sys.argv[3])
    except Exception as exc:
        print("GNB_WRITE=FAIL: " + str(exc))
        return 1

if __name__ == "__main__":
    raise SystemExit(main())
