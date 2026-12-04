#!/usr/bin/env python3
"""Cross-check a GNB1 v2 file's JSON manifest and tensor table against Gravity Brain config.

Run gravity_gnb_v2_inspect first for container checksum, bounds, overlap and FP32 checks.
This script validates architecture metadata and that each binary tensor record agrees
with the manifest. It does not load or execute model weights.
"""
import json
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from gravity_architecture_validator import validate as validate_architecture

HEADER = struct.Struct("<8sIIQQQQ")
RECORD = struct.Struct("<HHIQQQ4Q")
MAX_MANIFEST = 16 * 1024 * 1024
MAX_TENSORS = 100_000

def inspect_metadata(path, cfg):
    errors = []
    with open(path, "rb") as f:
        raw = f.read(HEADER.size)
        if len(raw) != HEADER.size:
            return ["truncated GNB header"], None
        magic, version, header_bytes, manifest_bytes, count, payload_bytes, _checksum = HEADER.unpack(raw)
        if magic != b"GRAVGNB1" or version != 2 or header_bytes != HEADER.size:
            return ["unsupported GNB1 header/version"], None
        if manifest_bytes > MAX_MANIFEST or count > MAX_TENSORS:
            return ["manifest/tensor count exceeds safety limit"], None
        file_size = Path(path).stat().st_size
        payload_start = HEADER.size + manifest_bytes
        if payload_start > file_size or payload_bytes != file_size - payload_start:
            return ["file length does not match header"], None
        try:
            manifest_raw = f.read(manifest_bytes)
            manifest = json.loads(manifest_raw.decode("utf-8"))
        except Exception as exc:
            return [f"manifest JSON invalid: {exc}"], None

        records = []
        cursor = 0
        for index in range(count):
            if cursor + RECORD.size > payload_bytes:
                errors.append(f"tensor record {index} exceeds payload")
                break
            f.seek(payload_start + cursor)
            record_raw = f.read(RECORD.size)
            if len(record_raw) != RECORD.size:
                errors.append(f"tensor record {index} truncated")
                break
            name_bytes, dtype, rank, elements, offset, nbytes, *dims = RECORD.unpack(record_raw)
            cursor += RECORD.size
            if not 1 <= name_bytes <= 255 or not 1 <= rank <= 4:
                errors.append(f"tensor record {index} has invalid name length/rank")
                break
            name_raw = f.read(name_bytes)
            if len(name_raw) != name_bytes:
                errors.append(f"tensor name {index} truncated")
                break
            cursor += name_bytes
            try:
                name = name_raw.decode("utf-8")
            except UnicodeDecodeError:
                errors.append(f"tensor name {index} is not UTF-8")
                continue
            shape = dims[:rank]
            if dtype != 1 or any(d <= 0 for d in shape) or any(d != 0 for d in dims[rank:]):
                errors.append(f"tensor {name} has invalid dtype/shape encoding")
                continue
            product = 1
            for dim in shape:
                product *= dim
            if product != elements or nbytes != elements * 4:
                errors.append(f"tensor {name} element/byte count mismatch")
                continue
            if offset > payload_bytes or nbytes > payload_bytes - offset:
                errors.append(f"tensor {name} payload range out of bounds")
                continue
            records.append({"name": name, "shape": shape})
        if cursor > payload_bytes:
            errors.append("tensor table exceeds payload")
        return errors, {"manifest": manifest, "records": records}

def validate_file(path, cfg):
    errors, parsed = inspect_metadata(path, cfg)
    if errors:
        return errors
    manifest = parsed["manifest"]
    records = parsed["records"]
    errors.extend(validate_architecture(manifest, cfg))
    manifest_map = {t.get("name"): t.get("shape") for t in manifest.get("tensors", [])
                    if isinstance(t, dict) and isinstance(t.get("name"), str)}
    record_map = {}
    for record in records:
        name = record["name"]
        if name in record_map:
            errors.append(f"duplicate binary tensor: {name}")
        record_map[name] = record["shape"]
    if len(records) != manifest.get("tensor_count", len(records)):
        errors.append("manifest tensor_count does not match binary record count")
    if manifest_map != record_map:
        errors.append("binary tensor names/shapes do not exactly match manifest")
        missing = sorted(set(manifest_map) - set(record_map))
        extra = sorted(set(record_map) - set(manifest_map))
        if missing:
            errors.append("binary missing tensors: " + ", ".join(missing[:8]))
        if extra:
            errors.append("binary unexpected tensors: " + ", ".join(extra[:8]))
    return errors

def main():
    if len(sys.argv) != 2:
        print("usage: python3 gravity_gnb_architecture_check.py MODEL.gnb")
        return 2
    cfg = json.loads((HERE.parent / "model_config.json").read_text())
    errors = validate_file(sys.argv[1], cfg)
    if errors:
        for error in errors:
            print("GNB_ARCH_ERROR=" + error)
        print("GNB_ARCHITECTURE_CROSSCHECK=FAIL")
        return 1
    print("GNB_MANIFEST_ARCHITECTURE=PASS")
    print("GNB_BINARY_TENSOR_MAP=PASS")
    print("GNB_ARCHITECTURE_CROSSCHECK=PASS")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
