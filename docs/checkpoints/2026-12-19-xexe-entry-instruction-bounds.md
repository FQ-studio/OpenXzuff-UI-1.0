# 2026-12-26 — XEXE entry instruction bounds: exact-head verification

## Repository and branch
- Repository: `FQ-studio/OpenXzuff-UI-1.0`
- Branch: `fix/xexe-entry-minimum-instruction-bytes`
- Pull request: #37, stacked on PR #36, itself stacked on PR #16.
- Exact code head verified: `5471ffdc306a74f1c125c4c5400ff7ed1fc3102e`.

## Source change carried by this branch
The XEXE v1 validator rejects an RV64IMAC entry point when fewer than 2 bytes remain in the code payload. This closes the case where a 2-byte-aligned entry points at the final byte of an odd-sized payload.
- Added `XexeValidationError::TruncatedEntryInstruction` and its diagnostic.
- Added a negative fixture: 3-byte code payload, entry at payload offset 2.
- Retained positive coverage for an aligned interior entry with at least 2 bytes remaining.
- The check follows the existing code-size and entry-range checks, so the subtraction `codeSize - entryOffsetInCode` is bounded by the validated entry range.

## Exact-head GitHub Actions evidence
All three pull_request runs below report `completed / success` for exact head `5471ffdc306a74f1c125c4c5400ff7ed1fc3102e` (26 December 2026):
- Runtime/Core run [50408480248](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/50408480248): job completed successfully. Steps include Xzuff Go/compiler and Coder Checker tests, compiler-produced Gravity kernel .xexe fixture, Gravity RV64 NDK configure/build/example, Android SDK+NDK installation, Android ARM64 xgo cross-compile and packaging, and the remaining runtime/3D smoke steps.
- VisionFive 2 readiness run [50408480253](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/50408480253): host smoke, strict-warning build, registered host tests and board-contract checks completed successfully. This is hosted validation, not a physical-board boot.
- Windows Host Smoke run [50408480299](https://github.com/FQ-studio/OpenXzuff-UI-1.0/actions/runs/50408480299): configure, build and compiler/CLI/XEXE tests completed successfully.

The Actions job-step records were inspected. They establish CI success for these configured steps. They do not establish physical hardware operation or QEMU execution of this .xexe validator change.

## Scope and remaining gates
- XEXE v1 remains a 32-byte-header, code-only format.
- The validator performs structural validation only; it does not map memory or launch a process.
- Data/BSS segments, relocations, production linker, CRT/startup and general user-process loader remain incomplete.
- `xgo run` remains unsupported until the general application loader exists.
- Xzuff Go remains limited to a single `main` returning a compile-time i32 constant expression.
- RV64 NDK remains freestanding C object-only; no production C/C++ runtime or linker is claimed.
- No QEMU run or physical hardware boot is claimed for PR #37.

## Next gates
1. Review and merge the stacked prerequisites in dependency order; do not merge PR #37 independently of #36 and #16.
2. Design XEXE v2 CODE/DATA/BSS segments and relocation records.
3. Define the linker/loader contract before implementing a production Gravity linker.
4. Add end-to-end QEMU execution only after the kernel loader consumes the same XEXE contract.
