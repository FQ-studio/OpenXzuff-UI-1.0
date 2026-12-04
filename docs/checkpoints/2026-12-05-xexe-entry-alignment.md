# 2026-12-05 — Gravity XEXE RV64 entry-alignment hardening

## Repository state

- Repository: FQ-studio/OpenXzuff-UI-1.0
- Base: PR #16 head `b9a41e197446219f9e3191dbad255bad4c8bab79`
- Work branch: `fix/xexe-rv64-entry-alignment`
- Scope: kernel-side validation of the existing code-only Gravity .xexe v1 image.

## Change made

RV64IMAC uses IALIGN=16, so instruction addresses must be at least 2-byte aligned. The previous XEXE validator checked that the entry point was inside the code payload, but did not reject an odd byte offset. Such an image could pass structural validation and then fault when the CPU attempts instruction fetch.

This change:

- Adds `XexeValidationError::MisalignedEntry`.
- Rejects odd absolute entry offsets after the existing range check.
- Reports a specific diagnostic: `entry offset is not 2-byte aligned for RV64IMAC`.
- Adds a negative fixture with entry offset `GRAVITY_XEXE_HEADER_SIZE + 1`.
- Keeps the valid compiler-generated entry at offset 32 unchanged.

## Files changed

- `Kernel/include/openxzuff/kernel/xexe_loader.hpp`
- `Kernel/src/xexe_loader.cpp`
- `tests/xexe_loader_test.cpp`

## Validation state

- Source changes were committed to this branch through GitHub.
- GitHub Actions results have not yet been inspected for this branch at checkpoint creation.
- Do not claim CTest, compiler build, QEMU, or hardware execution passed until a run on this branch reports success.
- This is a validation hardening change only. It does not implement the general .xexe process loader, memory mapping, linker, relocations, data/BSS segments, or runtime startup.

## Existing Xzuff Go / SDK / NDK baseline (PR #16)

The underlying PR #16 branch currently provides:

- A restricted Xzuff Go compiler accepting one `main() returns i32` constant expression.
- Compile-time checked i64 expression evaluation with final i32 range checking.
- RV64 Exit-stub emission into Gravity .xexe v1.
- Shared Gravity ABI / .xexe v1 constants in the SDK header.
- xgo create/check/test/build; `xgo run` correctly reports that a general process loader is missing.
- A freestanding RV64 C object NDK using `riscv64-unknown-elf-gcc`.
- Android ARM64 cross-build/package of the xgo/compiler/checker host tools.

PR #16 remains draft and unmerged. The compiler does not yet support variables or runtime arithmetic. The NDK does not yet provide a production linker, relocations, CRT, libc, or C++ runtime.

## Next gates

1. Run the focused XEXE validator CTest and full host CTest on this branch.
2. Run the relevant Runtime/Core and RV64 S-Mode/QEMU workflows against the same code head.
3. Design a versioned segment/data/BSS/relocation contract before implementing the linker.
4. Implement general user-process loading and startup before enabling `xgo run`.
5. Expand the Xzuff Go typed AST/IR and runtime code generation.
