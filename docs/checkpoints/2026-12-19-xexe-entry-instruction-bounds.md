# 2026-12-19 — XEXE entry instruction bounds

## Repository and branch
- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Branch: `fix/xexe-entry-minimum-instruction-bytes`
- Parent: `fix/xexe-rv64-entry-alignment` (PR #36), itself stacked on PR #16.
- This branch must not be merged independently of its parent stack.

## Source change
The XEXE v1 validator previously checked that the entry offset was inside the code payload and 2-byte aligned. That still allowed an even entry offset at the final byte of an odd-sized code payload. Such an entry cannot contain even the shortest RV64IMAC instruction (a 16-bit compressed instruction).

Changes:
- Added `XexeValidationError::TruncatedEntryInstruction`.
- After range and alignment validation, compute the entry's offset within the code payload and require at least 2 bytes to remain.
- Added a negative regression fixture with a 3-byte code payload and entry at payload offset 2.
- Preserved the existing positive test for a 2-byte-aligned interior entry with at least 2 bytes remaining.
- Added a diagnostic string for the new validation error.

## Commits
- `2b49dc9fbb4c5d13d69ab8c319405bd175f8375a` — header error enum.
- `46dace9231f52a9156a00b6ad90fdd967627a471` — validator bounds check.
- `df933e5876264beba880c45df02675682ce7643d` — regression test.

## Validation evidence
The parent PR #36 head `b9a41e197446219f9e3191dbad255bad4c8bab79` has three completed GitHub Actions runs:
- Runtime/Core run [46082383114](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46082383114): success.
- VisionFive 2 readiness run [46082383085](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46082383085): success for hosted build/contract checks only; not a physical-board boot.
- Xzuff Go Windows host run [46082383156](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/46082383156): success.

These runs predate the three commits above and do not validate the new truncated-instruction regression. No PASS is claimed for this branch until Actions on its exact head commit complete successfully. No QEMU or physical hardware execution is claimed.

## Scope and remaining gates
- XEXE v1 remains a 32-byte-header, code-only format.
- The validator still performs structural validation only; it does not map memory or launch a process.
- Data/BSS segments, relocations, production linker, CRT/startup and general user-process loader remain incomplete.
- `xgo run` remains unsupported until the general application loader exists.
- The compiler remains limited to a single `main` returning a compile-time i32 constant expression.
- RV64 NDK remains freestanding C object-only; no production C/C++ runtime or linker is claimed.

## Next gates
1. Inspect exact-head Windows, Linux/Runtime and VisionFive 2 Actions for this branch.
2. Run focused XEXE validator tests and the full registered CTest suite.
3. Add integrated QEMU coverage only after the kernel path consumes the same validator and loader contract.
4. Design XEXE v2 segments and relocations before implementing the production linker.
