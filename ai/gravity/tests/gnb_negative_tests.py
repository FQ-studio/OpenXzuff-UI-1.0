#!/usr/bin/env python3
"""Negative format tests for the GNB v1 converter/verifier."""
from __future__ import annotations

import pathlib
import struct
import subprocess
import sys
import tempfile


def u16(data: bytes | bytearray, offset: int) -> int:
    return struct.unpack_from("<H", data, offset)[0]


def u32(data: bytes | bytearray, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def u64(data: bytes | bytearray, offset: int) -> int:
    return struct.unpack_from("<Q", data, offset)[0]


def put16(data: bytearray, offset: int, value: int) -> None:
    struct.pack_into("<H", data, offset, value)


def put32(data: bytearray, offset: int, value: int) -> None:
    struct.pack_into("<I", data, offset, value)


def put64(data: bytearray, offset: int, value: int) -> None:
    struct.pack_into("<Q", data, offset, value)


def fnv1a64(data: bytes | bytearray) -> int:
    value = 14695981039346656037
    for byte in data:
        value ^= byte
        value = (value * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return value


def expect_bad_gnb(converter: pathlib.Path, temp: pathlib.Path,
                   valid: bytes, name: str, mutate, update_checksum: bool = True) -> None:
    candidate = bytearray(valid)
    mutate(candidate)
    if update_checksum:
        put64(candidate, 48, fnv1a64(candidate[56:]))
    path = temp / f"{name}.gnb"
    path.write_bytes(candidate)
    result = subprocess.run([str(converter), "--verify", str(path)],
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if result.returncode == 0:
        raise SystemExit(f"GNB verifier accepted malformed case: {name}")


def expect_bad_elf(converter: pathlib.Path, temp: pathlib.Path,
                   valid: bytes, name: str, mutate) -> None:
    candidate = bytearray(valid)
    mutate(candidate)
    source = temp / f"{name}.elf"
    output = temp / f"{name}.out.gnb"
    source.write_bytes(candidate)
    result = subprocess.run([str(converter), str(source), str(output)],
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if result.returncode == 0:
        raise SystemExit(f"ELF converter accepted malformed case: {name}")


def main() -> int:
    if len(sys.argv) != 4:
        raise SystemExit("usage: gnb_negative_tests.py CONVERTER ELF GNB")

    converter = pathlib.Path(sys.argv[1]).resolve()
    elf_path = pathlib.Path(sys.argv[2]).resolve()
    gnb_path = pathlib.Path(sys.argv[3]).resolve()
    elf = elf_path.read_bytes()
    gnb = gnb_path.read_bytes()

    if len(gnb) < 56 or u32(gnb, 24) == 0:
        raise SystemExit("valid GNB fixture has no segment table")
    count = u32(gnb, 24)
    first = 56
    payload_start = u64(gnb, 40)

    with tempfile.TemporaryDirectory(prefix="gravity-gnb-negative-") as directory:
        temp = pathlib.Path(directory)

        expect_bad_gnb(converter, temp, gnb, "header-flags",
                       lambda b: put32(b, 12, 1), update_checksum=False)
        expect_bad_gnb(converter, temp, gnb, "header-reserved",
                       lambda b: put32(b, 28, 1), update_checksum=False)
        expect_bad_gnb(converter, temp, gnb, "wrong-architecture",
                       lambda b: put32(b, 8, 2), update_checksum=False)
        expect_bad_gnb(converter, temp, gnb, "entry-outside-executable-segment",
                       lambda b: put64(b, 16, 0), update_checksum=False)
        expect_bad_gnb(converter, temp, gnb, "wrong-table-offset",
                       lambda b: put64(b, 32, 57), update_checksum=False)
        expect_bad_gnb(converter, temp, gnb, "wrong-payload-offset",
                       lambda b: put64(b, 40, payload_start - 1), update_checksum=False)
        expect_bad_gnb(converter, temp, gnb, "segment-writable-executable",
                       lambda b: put32(b, first + 40, 3))
        expect_bad_gnb(converter, temp, gnb, "segment-unknown-flags",
                       lambda b: put32(b, first + 40, 8))
        expect_bad_gnb(converter, temp, gnb, "segment-reserved",
                       lambda b: put32(b, first + 44, 1))
        expect_bad_gnb(converter, temp, gnb, "segment-invalid-alignment",
                       lambda b: put64(b, first + 32, 3))
        expect_bad_gnb(converter, temp, gnb, "segment-zero-memory",
                       lambda b: (put64(b, first + 8, 0), put64(b, first + 16, 0)))
        expect_bad_gnb(converter, temp, gnb, "segment-file-larger-than-memory",
                       lambda b: (put64(b, first + 8, 1), put64(b, first + 16, 2)))
        expect_bad_gnb(converter, temp, gnb, "segment-address-overflow",
                       lambda b: (put64(b, first, 0xFFFFFFFFFFFFFFF0),
                                  put64(b, first + 8, 0x40),
                                  put64(b, first + 16, 0),
                                  put64(b, first + 32, 1)))
        expect_bad_gnb(converter, temp, gnb, "segment-payload-out-of-bounds",
                       lambda b: (put64(b, first + 8, 1), put64(b, first + 16, 1),
                                  put64(b, first + 24, len(b)),
                                  put64(b, first + 32, 1)))
        expect_bad_gnb(converter, temp, gnb, "segment-payload-inside-table",
                       lambda b: put64(b, first + 24, 56))
        expect_bad_gnb(converter, temp, gnb, "checksum-corruption",
                       lambda b: b.__setitem__(-1, b[-1] ^ 0x80),
                       update_checksum=False)

        if count > 1:
            second = first + 48
            expect_bad_gnb(converter, temp, gnb, "overlapping-virtual-segments",
                           lambda b: put64(b, second, u64(b, first)))
            expect_bad_gnb(converter, temp, gnb, "overlapping-payload-ranges",
                           lambda b: (put64(b, first + 8, 1), put64(b, first + 16, 1),
                                      put64(b, first + 32, 1), put64(b, first + 24, payload_start),
                                      put64(b, second + 8, 1), put64(b, second + 16, 1),
                                      put64(b, second + 32, 1), put64(b, second + 24, payload_start)))

        phoff = u64(elf, 32)
        phentsize = u16(elf, 54)
        phnum = u16(elf, 56)
        if phentsize != 56 or phnum == 0:
            raise SystemExit("ELF fixture does not contain the expected program-header table")
        load_headers = []
        for index in range(phnum):
            offset = phoff + index * phentsize
            if u32(elf, offset) == 1:
                load_headers.append(offset)
        if not load_headers:
            raise SystemExit("ELF fixture has no PT_LOAD segment")
        load = load_headers[0]

        expect_bad_elf(converter, temp, elf, "elf-version",
                       lambda b: put32(b, 20, 0))
        expect_bad_elf(converter, temp, elf, "elf-entry-outside-executable-segment",
                       lambda b: put64(b, 24, 0))
        expect_bad_elf(converter, temp, elf, "elf-invalid-program-header-size",
                       lambda b: put16(b, 54, 0))
        expect_bad_elf(converter, temp, elf, "elf-writable-executable-segment",
                       lambda b: put32(b, load + 4, 3))
        expect_bad_elf(converter, temp, elf, "elf-unknown-segment-flags",
                       lambda b: put32(b, load + 4, 8))
        expect_bad_elf(converter, temp, elf, "elf-invalid-alignment",
                       lambda b: put64(b, load + 48, 3))
        expect_bad_elf(converter, temp, elf, "elf-file-larger-than-memory",
                       lambda b: (put64(b, load + 32, 2), put64(b, load + 40, 1)))
        expect_bad_elf(converter, temp, elf, "elf-address-overflow",
                       lambda b: (put64(b, load + 16, 0xFFFFFFFFFFFFFFF0),
                                  put64(b, load + 32, 0), put64(b, load + 40, 0x40),
                                  put64(b, load + 48, 1)))
        expect_bad_elf(converter, temp, elf, "elf-file-range-out-of-bounds",
                       lambda b: (put64(b, load + 8, len(b)),
                                  put64(b, load + 32, 1), put64(b, load + 40, 1),
                                  put64(b, load + 48, 1)))
        expect_bad_elf(converter, temp, elf, "elf-dynamic-segment",
                       lambda b: put32(b, load, 2))

    print("GNB/ELF negative validation tests passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
