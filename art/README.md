# ART Minimal — Gravity-native Android Runtime Foundation

ART Minimal is the Android application-runtime compatibility layer planned for OpenXzuff UI on RV64. It is **not yet a complete Android ART implementation** and does not claim full Android app compatibility.

## Design goals

- Run a deliberately small, documented subset of DEX bytecode.
- Provide a managed runtime foundation: VM lifecycle, threads, class loading and exceptions.
- Add a real managed heap and garbage collector before executing untrusted DEX.
- Provide a curated Java Core Library subset (libcore).
- Provide JNI boundaries for native libraries.
- Provide an ELF dynamic linker for RV64 shared objects.
- Provide Android-compatible system properties and API-level queries.
- Route OS services through GLCA and Gravity Kernel, never Linux syscalls.

## Architecture

```text
Android / Java application
        |
   DEX + Java APIs
        |
  ART Minimal runtime
   |    |    |    |
  DEX  GC  libcore JNI
        |
  ELF linker + Bionic native libraries
        |
  GLCA (Linux-compatible + Android-compatible interfaces)
        |
  Gravity Kernel (native RV64 services)
```

## Module map

| Module | Responsibility | Initial status |
|---|---|---|
| `dex/` | DEX header/table bounds parser, SHA-1/Adler-32 integrity checker, map-list validator, MUTF-8-to-UTF-16 decoder, method/code-item extraction, subset verifier and interpreter pipeline | Partial implementation; complete DEX structure validation and opcode coverage remain incomplete |
| `runtime/` | VM lifecycle, threads, class loader, exceptions | Foundation scaffold |
| `gc/` | Managed heap, allocation, tracing and collection | Planned; not implemented |
| `libcore/` | Curated `java.lang`, `java.util`, `java.io`, `java.net` subset | Planned; not implemented |
| `jni/` | JNI types, tables, native method registration | Planned; not implemented |
| `linker/` | ELF64/RV64 loader, relocations and symbol resolution | Planned; not implemented |
| `system_properties/` | Android-compatible property read interface | Foundation scaffold |
| `api_level/` | Runtime API-level query | Foundation scaffold |
| `android/` | Android runtime interfaces and lifecycle integration | Planned; not implemented |

## Build

This foundation uses C++20 and CMake:

```sh
cmake -S art -B build/art -DCMAKE_BUILD_TYPE=Release
cmake --build build/art
ctest --test-dir build/art --output-on-failure
```

## Important boundaries

- A DEX parser is not a DEX virtual machine. Parsing, verification, execution, exception handling and class loading must be implemented and tested separately.
- A GC interface is not a collector. DEX object allocation must not be enabled until object layout, roots, write barriers and collection safety are implemented.
- Java Core Libraries are a substantial runtime dependency. Start with a small documented subset; do not claim full Java SE or Android framework coverage.
- JNI requires a stable ABI and native-library loader. It depends on the linker and Bionic compatibility layer.
- The dynamic linker must validate ELF64/RISC-V objects, map segments, apply relocations and enforce permissions. It must use GLCA memory/process interfaces.
- Android API level is a compatibility contract, not simply the device's marketing version. The value must be explicitly configured by the platform.
- Android framework services (Activity Manager, Package Manager, Binder, graphics, audio, etc.) are separate from ART and are not included merely by implementing the VM.

## Current implementation status

The current branch contains a bounded DEX header/ID-table parser, string-data byte lookup, class-data method lookup, bounded code_item extraction, a structural verifier for the interpreter's supported opcode subset, and a DEX method execution pipeline that converts code_item bytes to little-endian code units before verification and interpretation. The DEX module now includes a SHA-1 signature and Adler-32 checksum checker, a map-list structure validator, a strict MUTF-8-to-UTF-16 decoder with declared UTF-16 length validation, bounded class-data/code-item extraction, and an execution path that checks file integrity before running the currently supported opcode subset. Map-list validation is currently a separate API and is not yet mandatory in the execution pipeline. The DEX method execution pipeline now rejects files whose SHA-1 signature or Adler-32 checksum fails before parsing or executing a method. The interpreter supports only a selected opcode subset. GC and libcore remain limited prototypes. This branch does **not** yet run Android APKs or Java applications.
