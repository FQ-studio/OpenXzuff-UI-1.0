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
| `runtime/` | VM lifecycle, threads, class loader, exceptions | Lifecycle scaffold; class loading and managed execution remain incomplete |
| `gc/` | Managed heap, allocation, tracing and collection | Prototype mark/sweep heap; not yet integrated with DEX roots, barriers or thread safepoints |
| `libcore/` | Curated `java.lang`, `java.util`, `java.io`, `java.net` subset | String-only prototype; not Android libcore compatible |
| `jni/` | JNI types, tables, native method registration | Planned; not implemented |
| `linker/` | ELF64/RV64 loader, relocations and symbol resolution | Planned; not implemented |
| `system_properties/` | Android-compatible property read interface | Foundation scaffold |
| `api_level/` | Runtime API-level query | Basic API-level value provider |
| `package/` | APK ZIP inspection, stored-entry extraction with CRC32, v2/v3 signer structure checks, binary AndroidManifest metadata parser | Structural validation, stored-entry extraction and manifest metadata extraction are implemented; deflate decompression, cryptographic verifier and installer remain absent |
| `android/` | Android runtime interfaces and lifecycle integration | Documentation only; framework services are absent |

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

The current branch contains an APK archive inspector that validates the ZIP end record and central directory, rejects multi-disk/ZIP64/encrypted archives, rejects unsafe and duplicate entry paths, validates local-header references, requires `AndroidManifest.xml` and `classes.dex`, requires a structurally valid APK Signing Block containing a v2 or v3 scheme ID-value pair, parses the length-prefixed signer, signed-data, digest, certificate, additional-attribute, signature and public-key containers, rejects duplicate algorithm IDs, validates the outer DER SEQUENCE framing of certificate/public-key blobs, and checks that digest/signature algorithm ID sequences match. It refuses to accept an APK unless a caller supplies a signature-verifier callback that approves the original APK bytes. This is structural validation only: certificate X.509 semantics, public-key/certificate matching, cryptographic signatures, APK content chunk digests, signer rotation and rollback protections are not yet implemented. The callback remains an explicit trust boundary; the inspector is not an APK installer. The package layer can extract uncompressed ZIP entries and verify their CRC-32 values; deflated entries are explicitly rejected as unsupported. A binary AndroidManifest parser reads UTF-8/UTF-16 string pools, validates XML chunk bounds, Android attribute namespaces and element nesting, and extracts package name, version code/name, min SDK and target SDK. The APK-to-manifest adapter reruns APK inspection with the supplied signature-verifier callback before extracting the manifest; deflate decompression and package installation remain absent. It also contains a bounded DEX header/ID-table parser, string-data lookup and MUTF-8-to-UTF-16 decoding, class-data method lookup, bounded `code_item` instruction extraction, a structural verifier for the interpreter's supported opcode subset, and a DEX method execution pipeline. Before a method can execute, the pipeline checks the DEX SHA-1 signature and Adler-32 checksum, validates the fixed header and ID-table bounds, validates the map list and its fixed-section cross-references, resolves the requested method, checks the argument-register window, converts instruction bytes to little-endian code units, verifies the supported instruction subset, and invokes the interpreter. The map-list check is mandatory in this execution path. The parser now bounds and validates `try_item` ranges, encoded catch-handler lists, handler offsets, typed catch indexes and handler addresses before exposing a method. It also parses the DEX debug-info header, parameter-name indexes and debug opcodes, checking register indexes, string/type indexes, address progression, line progression and mandatory end-of-sequence termination. Other variable-length DEX data items and full cross-section consistency still require broader validation. The interpreter supports only a selected opcode subset and is not a complete Dalvik VM. The GC and libcore remain limited prototypes. The APK inspector does not install or launch packages, and its signature callback must be backed by a real cryptographic verifier before production use. This branch does **not** yet run Android APKs or Java applications.
